/*
 * The MIT License (MIT)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

/*
 * CAN driver for the GD32H73x/75x FlexCAN style peripheral.
 *
 * The register layout has nothing in common with either bxCAN or the Bosch
 * M_CAN used on STM32, so this is a separate implementation. The mailbox
 * partition deliberately mirrors the ChibiOS FDCANv2 LLD so that the
 * testhal CAN demos stay usable as a regression baseline.
 */
#pragma once

#include "AP_HAL_ChibiOS.h"

#if defined(GD32H7) && HAL_NUM_CAN_IFACES

#include "CANIface_GD32_Timings.h"

#ifndef HAL_CAN_RX_QUEUE_SIZE
#define HAL_CAN_RX_QUEUE_SIZE 128
#endif

static_assert(HAL_CAN_RX_QUEUE_SIZE <= 254, "Invalid CAN Rx queue size");

/**
 * Single CAN iface.
 * The application shall not use this directly.
 */
class ChibiOS::CANIface : public AP_HAL::CANIface
{
    struct CriticalSectionLocker {
        CriticalSectionLocker()
        {
            chSysLock();
        }
        ~CriticalSectionLocker()
        {
            chSysUnlock();
        }
    };

    /*
     * Mailbox partition. Seven mailboxes of 18 words each fit the 512 byte
     * CAN RAM, the first six receive and the last one transmits.
     *
     * The FDCANv2 LLD splits these four/three, but FlexCAN arbitrates
     * transmit mailboxes by identifier and offers no equivalent of the
     * bxCAN MCR_TXFP or the FDCAN TXBC.TFQM bit, both of which restore
     * request order.
     *
     * A single transmit mailbox is therefore the only way to keep frames in
     * the order the upper layer queued them, and it bounds the time a frame
     * can sit in hardware to one frame time plus the interrupt turnaround.
     *
     * MailboxWords is only valid while FDCTL.MDSZ selects 64 byte
     * mailboxes, which in turn requires CTL0.FDEN to stay asserted.
     */
    enum { NumMailboxes = 7 };
    enum { NumRxMailboxes = 6 };
    enum { NumTxMailboxes = 1 };
    enum { TxMailboxFirst = NumRxMailboxes };
    enum { MailboxWords = 18 };

    // CAN RAM is in the peripheral window, so accesses bypass the D-cache
    volatile uint32_t *mailbox(uint8_t index) const;

    // mailbox CODE field, the only way to query per-mailbox hardware state
    uint8_t mailboxCode(uint8_t index) const;

    // peripheral base address, GD32 headers expose these as plain addresses
    uint32_t can_;

    // state for the ISR RX handler, kept here to keep ISR stack usage low
    AP_HAL::CANFrame isr_rx_frame;
    CanRxItem isr_rx_item;

    CanRxItem rx_buffer[HAL_CAN_RX_QUEUE_SIZE];
    ByteBuffer rx_bytebuffer_;
    ObjectBuffer<CanRxItem> rx_queue_;
    CanTxItem pending_tx_[NumTxMailboxes];
#if !defined(HAL_BOOTLOADER_BUILD)
    // time the frame was handed to the hardware, used for the latency stats
    uint64_t tx_write_us_[NumTxMailboxes];
#endif
    bool initialised_;
    bool had_activity_;
    bool _detected_bus_off;
    AP_HAL::BinarySemaphore *sem_handle;

    const uint8_t self_index_;

    GD32CAN::Timings timings;
    GD32CAN::Timings fdtimings;
    uint32_t _bitrate;
    uint32_t _fdbitrate;

    bool softwareReset();
    bool enterInactiveMode();
    bool enterActiveMode();
    void setupMailboxes();
    bool setupPeripheral(bool enable_fd);

    // abort a transmit mailbox, the request is only latched here and the
    // outcome must be read back from CODE once the STAT flag arrives
    void abortTxMailbox(uint8_t index);

    void writeTxMailbox(uint8_t index, const AP_HAL::CANFrame& frame,
                        uint64_t tx_deadline, CanIOFlags flags);

    bool readRxMailbox(uint8_t index, uint64_t timestamp_us);

    void discardTimedOutTxMailboxes(uint64_t current_time);

    bool canAcceptNewTxFrame();

    bool isRxBufferEmpty() const;

    void pollErrorFlags();

    void clearErrors();

    void checkAvailable(bool& read, bool& write,
                        const AP_HAL::CANFrame* pending_tx);

#if !defined(HAL_BOOTLOADER_BUILD)
    /*
      additional statistics, err0 and err1 are a snapshot latched by the
      bus off vector so the failure cause survives until it is read out
     */
    struct bus_stats : public AP_HAL::CANIface::bus_stats_t {
        uint32_t num_events;
        uint32_t err0;
        uint32_t err1;
        /*
          Live accumulators for the window in progress. err1_acc ors every
          ERR1 snapshot together and num_err_int counts polled ERRSF events,
          while the two latency figures bracket the time a frame spends
          inside the driver. A near zero budget means the frame was already
          stale before a mailbox was free to take it.
         */
        uint32_t err1_acc;
        uint32_t num_err_int;
        uint32_t min_tx_budget_us;
        uint32_t max_tx_latency_us;
        /*
          Last completed window. get_stats() only promotes the live values
          once they hold a sample, so reading the file twice returns the
          same window instead of an empty one.
         */
        uint32_t win_err1_acc;
        uint32_t win_num_err_int;
        uint32_t win_min_tx_budget_us;
        uint32_t win_max_tx_latency_us;
    } stats;
#endif

public:
    /******************************************
     *   Common CAN methods                   *
     * ****************************************/
    CANIface(uint8_t index);
    CANIface();
    static uint8_t next_interface;

    // Initialise CAN Peripheral
    bool init(const uint32_t bitrate, const OperatingMode mode) override {
        return init(bitrate, 0, mode);
    }

    bool init(const uint32_t bitrate, const uint32_t fdbitrate, const OperatingMode mode) override;

    // Put frame into Tx mailbox, returns negative on error, 0 on buffer full,
    // 1 on successfully pushing a frame out
    int16_t send(const AP_HAL::CANFrame& frame, uint64_t tx_deadline,
                 CanIOFlags flags) override;

    // Receive frame from Rx queue, returns negative on error, 0 on nothing
    // available, 1 on successfully popping a frame
    int16_t receive(AP_HAL::CANFrame& out_frame, uint64_t& out_timestamp_us,
                    CanIOFlags& out_flags) override;

    // returns true if busoff state was detected and not handled yet
    bool is_busoff() const override
    {
        return _detected_bus_off;
    }

    void clear_rx() override;

#if !defined(HAL_BUILD_AP_PERIPH) && !defined(HAL_BOOTLOADER_BUILD)
    // Get total number of Errors discovered
    uint32_t getErrorCount() const override;
#endif

    // returns true if init was successfully called
    bool is_initialized() const override
    {
        return initialised_;
    }

    /******************************************
     * Select Method                          *
     * ****************************************/
    // wait until selected event is available, false when timed out waiting else true
    bool select(bool &read, bool &write,
                const AP_HAL::CANFrame* const pending_tx,
                uint64_t blocking_deadline) override;

    // setup event handle for waiting on events
    bool set_event_handle(AP_HAL::BinarySemaphore *handle) override;

#if !defined(HAL_BUILD_AP_PERIPH) && !defined(HAL_BOOTLOADER_BUILD)
    // fetch stats text and return the size of the same,
    // results available via @SYS/can0_stats.txt or @SYS/can1_stats.txt
    void get_stats(ExpandingString &str) override;
#endif

#if !defined(HAL_BOOTLOADER_BUILD)
    /*
      return statistics structure
     */
    const bus_stats_t *get_statistics(void) const override {
        return &stats;
    }
#endif

    /************************************
     * Methods used inside interrupt    *
     ************************************/
    void handleTxMailboxInterrupt(uint8_t index, uint64_t timestamp_us);
    void handleTxInterrupt(uint64_t timestamp_us);
    void handleRxInterrupt(uint64_t timestamp_us);
    void handleBusOffInterrupt();
    void pollErrorFlagsFromISR(void);
    void signalEventFromISR();

    // CAN peripheral base addresses, GD32 headers give plain addresses
    static constexpr uint32_t Can[HAL_NUM_CAN_IFACES] = { HAL_CAN_BASE_LIST };

protected:
    bool add_to_rx_queue(const CanRxItem &rx_item) override {
        return rx_queue_.push(rx_item);
    }

    int8_t get_iface_num(void) const override {
        return self_index_;
    }
};

#endif // defined(GD32H7) && HAL_NUM_CAN_IFACES

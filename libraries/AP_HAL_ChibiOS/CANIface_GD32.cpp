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

#include <hal.h>
#include "AP_HAL_ChibiOS.h"

#if HAL_NUM_CAN_IFACES
#include <AP_Math/AP_Math.h>
#include <AP_CANManager/AP_CANManager.h>
#include <AP_Common/ExpandingString.h>

#if defined(GD32H7)
#include "CANIface_GD32.h"

extern const AP_HAL::HAL& hal;

/*
 * All three instances are clocked from the same source, so a single
 * constant is enough. The FD timing table in the solver is only valid at
 * this frequency and rejects anything else.
 */
#define GD32_CANCLK GD32_CAN1CLK

static_assert(GD32_CAN0CLK == GD32_CANCLK && GD32_CAN2CLK == GD32_CANCLK,
              "GD32 CAN instances must share one kernel clock");
static_assert(GD32_CANCLK == 300U*1000U*1000U,
              "GD32 CAN kernel clock must be 300MHz for the FD timing table");

/*
 * Mailbox descriptor helpers, the vendor header only supplies the field
 * masks. Same definitions as the private ones in the FDCANv2 LLD.
 */
#define GD32_MDES0_CODE(code)   (((uint32_t)(code) << 24U) & CAN_MDES0_CODE)
#define GD32_MDES0_DLC(dlc)     (((uint32_t)(dlc) << 16U) & CAN_MDES0_DLC)
#define GD32_MDES1_STD(id)      (((uint32_t)(id) << 18U) & CAN_MDES1_ID_STD)
#define GD32_MDES1_EXT(id)      ((uint32_t)(id) & (CAN_MDES1_ID_EXD | CAN_MDES1_ID_STD))

// write-1-clear error flags, ERRSI is a state field and must not be listed.
// ERRSF is excluded, it is the AbortOnError latch owned by pollErrorFlagsFromISR()
#define GD32_ERROR_CLEAR_MASK   (CAN_ERR1_BOF |                             \
                                 CAN_ERR1_RWERRIF | CAN_ERR1_TWERRIF |      \
                                 CAN_ERR1_BORF | CAN_ERR1_ERRFSF |          \
                                 CAN_ERR1_ERROVR)

#define GD32_MODE_TIMEOUT       0x00100000U
#define GD32_MAILBOX_INT_MASK   0x7FU

using namespace ChibiOS;

#if HAL_CANMANAGER_ENABLED
#define Debug(fmt, args...) do { AP::can().log_text(AP_CANManager::LOG_DEBUG, "CANFDIface", fmt, ##args); } while (0)
#else
#define Debug(fmt, args...)
#endif

constexpr uint32_t CANIface::Can[];
static ChibiOS::CANIface* can_ifaces[HAL_NUM_CAN_IFACES];

// physical peripheral index to logical interface index, -1 when unused
static constexpr int8_t can_iface_to_idx[3] = { HAL_CAN_INTERFACE_REV_LIST };

uint8_t CANIface::next_interface;

#if !defined(HAL_BOOTLOADER_BUILD)
#define PERF_STATS(x) (x++)
#else
#define PERF_STATS(x)
#endif

static ChibiOS::CANIface *iface_for_peripheral(uint8_t phys_index)
{
    if (phys_index >= 3) {
        return nullptr;
    }
    const int8_t idx = can_iface_to_idx[phys_index];
    if (idx < 0 || can_ifaces[idx] == nullptr || !can_ifaces[idx]->is_initialized()) {
        return nullptr;
    }
    return can_ifaces[idx];
}

CANIface::CANIface(uint8_t index) :
    rx_bytebuffer_((uint8_t*)rx_buffer, sizeof(rx_buffer)),
    rx_queue_(&rx_bytebuffer_),
    self_index_(index)
{
    if (index >= HAL_NUM_CAN_IFACES) {
        AP_HAL::panic("Bad CANIface index.");
    } else {
        can_ = Can[index];
    }
}

// constructor suitable for array
CANIface::CANIface() :
    CANIface(next_interface++)
{}

volatile uint32_t *CANIface::mailbox(uint8_t index) const
{
    return (volatile uint32_t *)(CAN_RAM(can_) + index * MailboxWords * 4U);
}

uint8_t CANIface::mailboxCode(uint8_t index) const
{
    return (uint8_t)GET_MDES0_CODE(mailbox(index)[0]);
}

bool CANIface::softwareReset()
{
    CAN_CTL0(can_) |= CAN_CTL0_SWRST;
    for (uint32_t timeout = GD32_MODE_TIMEOUT; timeout > 0; timeout--) {
        if ((CAN_CTL0(can_) & CAN_CTL0_SWRST) == 0) {
            return true;
        }
    }
    return false;
}

bool CANIface::enterInactiveMode()
{
    /*
     * CANDIS and PNEN may be changed before the inactive state is reached,
     * PNMOD is protected and can only be cleared once INAS is asserted.
     */
    CAN_CTL0(can_) &= ~(CAN_CTL0_CANDIS | CAN_CTL0_PNEN);
    CAN_CTL0(can_) |= CAN_CTL0_HALT | CAN_CTL0_INAMOD;

    const uint32_t wanted = CAN_CTL0_NRDY | CAN_CTL0_INAS;
    for (uint32_t timeout = GD32_MODE_TIMEOUT; timeout > 0; timeout--) {
        if ((CAN_CTL0(can_) & wanted) == wanted) {
            CAN_CTL0(can_) &= ~CAN_CTL0_PNMOD;
            return true;
        }
    }
    return false;
}

bool CANIface::enterActiveMode()
{
    CAN_CTL0(can_) &= ~(CAN_CTL0_HALT | CAN_CTL0_INAMOD);
    for (uint32_t timeout = GD32_MODE_TIMEOUT; timeout > 0; timeout--) {
        if ((CAN_CTL0(can_) & CAN_CTL0_INAS) == 0) {
            return true;
        }
    }
    return false;
}

void CANIface::setupMailboxes()
{
    /*
     * Accept everything: a zero private filter means don't care on every
     * bit. Hardware filtering beyond accept-all was never validated on
     * this peripheral and DroneCAN needs all frames anyway.
     */
    for (uint8_t i = 0; i < NumRxMailboxes; i++) {
        volatile uint32_t *mb = mailbox(i);
        CAN_STAT(can_) = 1U << i;
        mb[1] = 0;
        mb[0] = GD32_MDES0_CODE(CAN_MB_RX_STATUS_EMPTY);
        CAN_RFIFOMPF(can_, i) = 0;
    }
    for (uint8_t i = 0; i < NumTxMailboxes; i++) {
        mailbox(TxMailboxFirst + i)[0] = GD32_MDES0_CODE(CAN_MB_TX_STATUS_INACTIVE);
    }
}

bool CANIface::setupPeripheral(bool enable_fd)
{
    if (!softwareReset() || !enterInactiveMode()) {
        return false;
    }

    // CAN RAM powers up with random content, clear all seven mailboxes
    for (uint8_t i = 0; i < NumMailboxes; i++) {
        volatile uint32_t *mb = mailbox(i);
        for (uint8_t w = 0; w < MailboxWords; w++) {
            mb[w] = 0;
        }
        CAN_RFIFOMPF(can_, i) = 0;
    }

    CAN_INTEN(can_) = 0;
    CAN_STAT(can_) = GD32_MAILBOX_INT_MASK;
    CAN_RMPUBF(can_) = 0;
    CAN_RFIFOPUBF(can_) = 0;

    CAN_BT(can_) = GD32CAN::encodeBT(timings);

    /*
     * RWERRIE and TWERRIE are deliberately left clear: they read back as
     * zero while CTL0.WERREN is low, so the error counters in CAN_ERR0 are
     * polled instead.
     *
     * ERRSIE stays clear as well, a disconnected bus raises it on every
     * retransmission. ERR1.ERRSF latches regardless and is polled.
     */
    uint32_t ctl1 = CAN_CTL1_BOIE;
#ifdef HAL_CAN_GD32_LOOPBACK_TEST
    ctl1 |= CAN_CTL1_LSCMOD;
#endif
    CAN_CTL1(can_) = ctl1;

    // CTL2 baseline taken from the validated vendor configuration
    CAN_CTL2(can_) = CAN_CTL2_ISO | CAN_CTL2_EFDIS | CAN_CTL2_IDERTR_RMF |
                     CAN_CTL2_RRFRMS | CAN_CTL2_RFO | CTL2_ASD(0x14U) |
                     CAN_CTL2_BORIE;

    CAN_CTL0(can_) &= ~(CAN_CTL0_RFEN | CAN_CTL0_DMAEN | CAN_CTL0_RPFQEN |
                        CAN_CTL0_MSZ);
    /*
     * MST is the abort-enable bit and must be set for the ABORT mailbox
     * code to have any effect. SRDIS disables self reception, the loopback
     * flag is served from software instead.
     *
     * FDEN is asserted even for a classic bus because FDCTL.MDSZ only
     * accepts writes while it is set, and MailboxWords assumes MDSZ selects
     * 64 byte mailboxes. Frame format stays per mailbox through MDES0.FDF.
     */
    CAN_CTL0(can_) |= CAN_CTL0_FDEN | CAN_CTL0_MST | CAN_CTL0_SRDIS |
                      CAN_CTL0_RPFQEN | CAN_MEMSIZE_32_UNIT;

    /*
     * FDBT is programmed in both modes so an unexpected BRS frame cannot be
     * sampled at an undefined data phase rate. The classic solver caps pts,
     * pbs1 and pbs2 at 8, which the narrower FDBT fields still hold.
     */
    CAN_FDBT(can_) = GD32CAN::encodeFDBT(enable_fd ? fdtimings : timings);

    uint32_t fdctl = CAN_FDCTL(can_);
    fdctl &= ~(CAN_FDCTL_TDCO | CAN_FDCTL_TDCEN | CAN_FDCTL_MDSZ |
               CAN_FDCTL_BRSEN);
    fdctl |= CAN_MAILBOX_DATA_SIZE_64_BYTES;
    if (enable_fd) {
        fdctl |= CAN_FDCTL_BRSEN;
    }
    CAN_FDCTL(can_) = fdctl;

    setupMailboxes();

    CAN_STAT(can_) = GD32_MAILBOX_INT_MASK;
    CAN_INTEN(can_) = GD32_MAILBOX_INT_MASK;

    return enterActiveMode();
}

bool CANIface::init(const uint32_t bitrate, const uint32_t fdbitrate, const OperatingMode mode)
{
    Debug("Bitrate %lu mode %d", static_cast<unsigned long>(bitrate), static_cast<int>(mode));
    if (self_index_ >= HAL_NUM_CAN_IFACES) {
        Debug("CAN drv init failed");
        return false;
    }
    if (can_ifaces[self_index_] == nullptr) {
        can_ifaces[self_index_] = this;
#if !defined(HAL_BOOTLOADER_BUILD)
        AP_HAL::get_HAL_mutable().can[self_index_] = this;
#endif
    }

    bitrate_ = bitrate;
    // filtering is not supported, init() always completes to the active state
    mode_ = mode;

    if (!GD32CAN::computeTimings(GD32_CANCLK, bitrate, timings)) {
        return false;
    }
    _bitrate = bitrate;

    const bool enable_fd = fdbitrate != 0;
    if (enable_fd && !GD32CAN::computeFDTimings(GD32_CANCLK, fdbitrate, fdtimings)) {
        return false;
    }
    _fdbitrate = fdbitrate;

    for (uint8_t i = 0; i < NumTxMailboxes; i++) {
        pending_tx_[i] = CanTxItem();
    }
    _detected_bus_off = false;
#if !defined(HAL_BOOTLOADER_BUILD)
    stats.min_tx_budget_us = UINT32_MAX;
#endif

    {
        CriticalSectionLocker lock;
        switch (can_) {
        case CAN0:
            rcuEnableCAN0(TRUE);
            rcuResetCAN0();
            break;
        case CAN1:
            rcuEnableCAN1(TRUE);
            rcuResetCAN1();
            break;
        case CAN2:
            rcuEnableCAN2(TRUE);
            rcuResetCAN2();
            break;
        default:
            return false;
        }

        if (!setupPeripheral(enable_fd)) {
            CAN_INTEN(can_) = 0;
            return false;
        }
    }

    /*
     * Seven vectors exist per instance but INTEN only covers the mailbox
     * flags, so all traffic arrives on MSG. BUSOFF carries the bus off
     * state changes enabled through CTL1/CTL2. ERR stays off because bus
     * errors are polled through ERR1.ERRSF. WKUP cannot fire because
     * CANDIS is never set, TEC/REC are the warning sources disabled along
     * with WERREN, and FASTERR only applies to the FD data phase.
     */
    switch (can_) {
#if defined(HAL_CAN_IFACE1_ENABLE)
    case CAN0:
        nvicEnableVector(GD32_CAN0_MSG_NUMBER, CORTEX_MAX_KERNEL_PRIORITY);
        nvicEnableVector(GD32_CAN0_BUSOFF_NUMBER, CORTEX_MAX_KERNEL_PRIORITY);
        break;
#endif
#if defined(HAL_CAN_IFACE2_ENABLE)
    case CAN1:
        nvicEnableVector(GD32_CAN1_MSG_NUMBER, CORTEX_MAX_KERNEL_PRIORITY);
        nvicEnableVector(GD32_CAN1_BUSOFF_NUMBER, CORTEX_MAX_KERNEL_PRIORITY);
        break;
#endif
#if defined(HAL_CAN_IFACE3_ENABLE)
    case CAN2:
        nvicEnableVector(GD32_CAN2_MSG_NUMBER, CORTEX_MAX_KERNEL_PRIORITY);
        nvicEnableVector(GD32_CAN2_BUSOFF_NUMBER, CORTEX_MAX_KERNEL_PRIORITY);
        break;
#endif
    default:
        return false;
    }

    initialised_ = true;
    return true;
}

void CANIface::writeTxMailbox(uint8_t index, const AP_HAL::CANFrame& frame,
                              uint64_t tx_deadline, CanIOFlags flags)
{
    uint32_t desc0 = GD32_MDES0_DLC(frame.dlc) |
                     GD32_MDES0_CODE(CAN_MB_TX_STATUS_DATA);
    uint32_t desc1;

    if (frame.isExtended()) {
        desc0 |= CAN_MDES0_IDE | CAN_MDES0_SRR;
        desc1 = GD32_MDES1_EXT(frame.id & AP_HAL::CANFrame::MaskExtID);
    } else {
        desc1 = GD32_MDES1_STD(frame.id & AP_HAL::CANFrame::MaskStdID);
    }
    if (frame.isRemoteTransmissionRequest()) {
        desc0 |= CAN_MDES0_RTR;
    }
#if HAL_CANFD_SUPPORTED
    if (frame.isCanFDFrame()) {
        desc0 |= CAN_MDES0_FDF | CAN_MDES0_BRS;
        desc0 &= ~CAN_MDES0_RTR;
    }
#endif

    const uint8_t mb_index = TxMailboxFirst + index;
    volatile uint32_t *mb = mailbox(mb_index);

    CAN_STAT(can_) = 1U << mb_index;
    for (uint8_t w = 2; w < MailboxWords; w++) {
        mb[w] = 0;
    }

    // CAN RAM holds the payload big endian, swap every word
    const uint8_t data_length = AP_HAL::CANFrame::dlcToDataLength(frame.dlc);
    for (uint8_t w = 0; w < (data_length + 3) / 4; w++) {
        mb[2 + w] = __builtin_bswap32(frame.data_32[w]);
    }

    // writing descriptor 0 arms the mailbox, it must be the last store
    mb[1] = desc1;
    mb[0] = desc0;

    CanTxItem& txi = pending_tx_[index];
    txi.deadline = tx_deadline;
    txi.frame = frame;
    txi.loopback = (flags & AP_HAL::CANIface::Loopback) != 0;
    txi.abort_on_error = (flags & AP_HAL::CANIface::AbortOnError) != 0;
    txi.index = mb_index;
    txi.aborted = false;
    txi.setup = true;
    txi.pushed = false;

#if !defined(HAL_BOOTLOADER_BUILD)
    const uint64_t now_us = AP_HAL::micros64();
    tx_write_us_[index] = now_us;
    const uint32_t budget_us = tx_deadline > now_us ?
                               uint32_t(tx_deadline - now_us) : 0;
    if (budget_us < stats.min_tx_budget_us) {
        stats.min_tx_budget_us = budget_us;
    }
#endif
}

int16_t CANIface::send(const AP_HAL::CANFrame& frame, uint64_t tx_deadline,
                       CanIOFlags flags)
{
    if (!initialised_) {
        return -1;
    }
    PERF_STATS(stats.tx_requests);
#if HAL_CANFD_SUPPORTED
    if (frame.isErrorFrame() || frame.dlc > 15 ||
        (frame.dlc > 8 && !frame.isCanFDFrame())) {
#else
    if (frame.isErrorFrame() || frame.dlc > 8) {
#endif
        PERF_STATS(stats.tx_rejected);
        return -1;
    }

    bool mailbox_full = false;
    {
        CriticalSectionLocker lock;

        int8_t index = -1;
        for (uint8_t i = 0; i < NumTxMailboxes; i++) {
            if (mailboxCode(TxMailboxFirst + i) == CAN_MB_TX_STATUS_INACTIVE) {
                index = i;
                break;
            }
        }
        if (index < 0) {
            PERF_STATS(stats.tx_overflow);
            mailbox_full = true;
        } else {
            writeTxMailbox(index, frame, tx_deadline, flags);
        }
    }

    if (mailbox_full) {
#if !defined(HAL_BOOTLOADER_BUILD)
        if (stats.tx_success == 0) {
            /*
             * Nothing has ever gone out, most likely no cable at all.
             * Let MAVCAN and multicast still carry the frame.
             */
            return AP_HAL::CANIface::send(frame, tx_deadline, flags);
        }
#endif
        return 0;
    }

    // MAVCAN forwarding, a failure there is not a bus error
    AP_HAL::CANIface::send(frame, tx_deadline, flags);

    return 1;
}

int16_t CANIface::receive(AP_HAL::CANFrame& out_frame, uint64_t& out_timestamp_us,
                          CanIOFlags& out_flags)
{
    {
        CriticalSectionLocker lock;
        CanRxItem rx_item;
        if (!rx_queue_.pop(rx_item) || !initialised_) {
            return 0;
        }
        out_frame = rx_item.frame;
        out_timestamp_us = rx_item.timestamp_us;
        out_flags = rx_item.flags;
    }

    return AP_HAL::CANIface::receive(out_frame, out_timestamp_us, out_flags);
}

void CANIface::clear_rx()
{
    CriticalSectionLocker lock;
    rx_queue_.clear();
}

bool CANIface::isRxBufferEmpty() const
{
    CriticalSectionLocker lock;
    return rx_queue_.available() == 0;
}

void CANIface::abortTxMailbox(uint8_t index)
{
    volatile uint32_t *mb = mailbox(TxMailboxFirst + index);
    const uint32_t desc0 = mb[0];

    // only a mailbox still holding a pending frame can be aborted
    if (GET_MDES0_CODE(desc0) != CAN_MB_TX_STATUS_DATA) {
        return;
    }
    mb[0] = (desc0 & ~CAN_MDES0_CODE) | GD32_MDES0_CODE(CAN_MB_TX_STATUS_ABORT);
}

bool CANIface::canAcceptNewTxFrame()
{
    if (!initialised_) {
        return false;
    }
    CriticalSectionLocker lock;
    for (uint8_t i = 0; i < NumTxMailboxes; i++) {
        const uint8_t code = mailboxCode(TxMailboxFirst + i);
        if (code == CAN_MB_TX_STATUS_INACTIVE) {
            return true;
        }
        /*
         * An abort that wins the race leaves the mailbox in ABORT with no
         * completion flag, reclaim it here so slots cannot leak.
         */
        if (code == CAN_MB_TX_STATUS_ABORT && pending_tx_[i].aborted) {
            volatile uint32_t *mb = mailbox(TxMailboxFirst + i);
            mb[0] = (mb[0] & ~CAN_MDES0_CODE) |
                    GD32_MDES0_CODE(CAN_MB_TX_STATUS_INACTIVE);
            pending_tx_[i].setup = false;
            return true;
        }
    }
    return false;
}

void CANIface::checkAvailable(bool& read, bool& write,
                              const AP_HAL::CANFrame* pending_tx)
{
    write = false;
    read = !isRxBufferEmpty();
    if (pending_tx != nullptr) {
        write = canAcceptNewTxFrame();
    }
}

bool CANIface::select(bool &read, bool &write,
                      const AP_HAL::CANFrame* const pending_tx,
                      uint64_t blocking_deadline)
{
    const bool in_read = read;
    const bool in_write = write;
    uint64_t time = AP_HAL::micros64();

    if (!read && !write) {
        return false;
    }

    discardTimedOutTxMailboxes(time);
    pollErrorFlags();
    clearErrors();

    checkAvailable(read, write, pending_tx);
    if ((read && in_read) || (write && in_write)) {
        return true;
    }
    while (time < blocking_deadline) {
        if (sem_handle == nullptr) {
            break;
        }
        IGNORE_RETURN(sem_handle->wait(blocking_deadline - time));
        checkAvailable(read, write, pending_tx);
        if ((read && in_read) || (write && in_write)) {
            return true;
        }
        time = AP_HAL::micros64();
    }
    return false;
}

bool CANIface::set_event_handle(AP_HAL::BinarySemaphore *handle)
{
    sem_handle = handle;
    return true;
}

void CANIface::discardTimedOutTxMailboxes(uint64_t current_time)
{
    if (!initialised_) {
        return;
    }
    CriticalSectionLocker lock;
    for (uint8_t i = 0; i < NumTxMailboxes; i++) {
        CanTxItem& txi = pending_tx_[i];
        if (txi.aborted || !txi.setup || txi.deadline >= current_time) {
            continue;
        }
        abortTxMailbox(i);
        txi.aborted = true;
        PERF_STATS(stats.tx_timedout);
    }
}

void CANIface::pollErrorFlags()
{
    if (!initialised_) {
        return;
    }
    CriticalSectionLocker lock;
    pollErrorFlagsFromISR();
}

void CANIface::clearErrors()
{
    if (!initialised_ || !_detected_bus_off) {
        return;
    }
    /*
     * Recovery is automatic while CTL1.ABORDIS stays clear, the controller
     * rejoins after 128 groups of 11 recessive bits. Only the software
     * latch has to be released here.
     */
    PERF_STATS(stats.num_busoff_err);
    _detected_bus_off = false;
}

#if !defined(HAL_BUILD_AP_PERIPH) && !defined(HAL_BOOTLOADER_BUILD)
uint32_t CANIface::getErrorCount() const
{
    CriticalSectionLocker lock;
    return stats.tx_rejected + stats.tx_overflow + stats.tx_abort +
           stats.tx_timedout + stats.rx_errors + stats.rx_overflow +
           stats.num_busoff_err;
}

void CANIface::get_stats(ExpandingString &str)
{
    /*
     * Only the window rollover and the register reads need the lock. The
     * formatting below runs on a copy, because holding interrupts off for
     * the whole printf would show up in the very latency it reports.
     */
    bus_stats snap;
    uint32_t err0_reg, err1_reg;
    {
        CriticalSectionLocker lock;

        /*
         * Close the window only once it holds a transmit sample. A client
         * that opens the file twice then sees the same numbers, and an idle
         * bus extends the window instead of reporting an empty one.
         */
        if (stats.min_tx_budget_us != UINT32_MAX) {
            stats.win_min_tx_budget_us = stats.min_tx_budget_us;
            stats.win_max_tx_latency_us = stats.max_tx_latency_us;
            stats.win_err1_acc = stats.err1_acc;
            stats.win_num_err_int = stats.num_err_int;
            stats.min_tx_budget_us = UINT32_MAX;
            stats.max_tx_latency_us = 0;
            stats.err1_acc = 0;
            stats.num_err_int = 0;
        }
        snap = stats;
        err0_reg = CAN_ERR0(can_);
        err1_reg = CAN_ERR1(can_);
    }

    str.printf("------- Clock Config -------\n"
               "CAN_CLK_FREQ:   %luMHz\n"
               "Std Timings: bitrate=%lu presc=%u\n"
               "sjw=%u pts=%u pbs1=%u pbs2=%u sample_point=%.1f%%\n"
               "FD Timings:  bitrate=%lu presc=%u\n"
               "sjw=%u pts=%u pbs1=%u pbs2=%u sample_point=%.1f%%\n"
               "------- CAN Interface Stats -------\n"
               "tx_requests:    %lu\n"
               "tx_rejected:    %lu\n"
               "tx_overflow:    %lu\n"
               "tx_success:     %lu\n"
               "tx_timedout:    %lu\n"
               "tx_abort:       %lu\n"
               "rx_received:    %lu\n"
               "rx_overflow:    %lu\n"
               "rx_errors:      %lu\n"
               "num_busoff_err: %lu\n"
               "num_events:     %lu\n"
               "min_tx_budget:  %luus (window)\n"
               "max_tx_latency: %luus (window)\n"
               "err_events:     %lu (window)\n"
               "TEC/REC:        %lu/%lu\n"
               "ERR1:           0x%08lx\n"
               "err1_acc:       0x%08lx (window)\n"
               "first_err0:     0x%08lx\n"
               "first_err1:     0x%08lx\n",
               GD32_CANCLK/1000000UL,
               _bitrate, unsigned(timings.prescaler),
               unsigned(timings.sjw), unsigned(timings.pts),
               unsigned(timings.pbs1), unsigned(timings.pbs2),
               timings.sample_point_permill/10.0f,
               _fdbitrate, unsigned(fdtimings.prescaler),
               unsigned(fdtimings.sjw), unsigned(fdtimings.pts),
               unsigned(fdtimings.pbs1), unsigned(fdtimings.pbs2),
               fdtimings.sample_point_permill/10.0f,
               snap.tx_requests,
               snap.tx_rejected,
               snap.tx_overflow,
               snap.tx_success,
               snap.tx_timedout,
               snap.tx_abort,
               snap.rx_received,
               snap.rx_overflow,
               snap.rx_errors,
               snap.num_busoff_err,
               snap.num_events,
               snap.win_min_tx_budget_us,
               snap.win_max_tx_latency_us,
               snap.win_num_err_int,
               uint32_t(err0_reg & CAN_ERR0_TECNT),
               uint32_t((err0_reg & CAN_ERR0_RECNT) >> 8),
               err1_reg,
               snap.win_err1_acc,
               snap.err0,
               snap.err1);
}
#endif // !HAL_BUILD_AP_PERIPH && !HAL_BOOTLOADER_BUILD

bool CANIface::readRxMailbox(uint8_t index, uint64_t timestamp_us)
{
    volatile uint32_t *mb = mailbox(index);
    const uint32_t desc0 = mb[0];
    const uint8_t code = (uint8_t)GET_MDES0_CODE(desc0);

    if (code != CAN_MB_RX_STATUS_FULL && code != CAN_MB_RX_STATUS_OVERRUN) {
        return false;
    }
    if (code == CAN_MB_RX_STATUS_OVERRUN) {
        PERF_STATS(stats.rx_errors);
    }

    const uint32_t desc1 = mb[1];
    AP_HAL::CANFrame &frame = isr_rx_frame;

    if ((desc0 & CAN_MDES0_IDE) != 0) {
        frame.id = AP_HAL::CANFrame::MaskExtID & GET_MDES1_ID_EXD(desc1);
        frame.id |= AP_HAL::CANFrame::FlagEFF;
    } else {
        frame.id = AP_HAL::CANFrame::MaskStdID & GET_MDES1_ID_STD(desc1);
    }
    if ((desc0 & CAN_MDES0_RTR) != 0) {
        frame.id |= AP_HAL::CANFrame::FlagRTR;
    }
    frame.dlc = (uint8_t)GET_MDES0_DLC(desc0);
#if HAL_CANFD_SUPPORTED
    frame.setCanFD((desc0 & CAN_MDES0_FDF) != 0);
#else
    if (frame.dlc > 8) {
        frame.dlc = 8;
    }
#endif

    const uint8_t data_length = AP_HAL::CANFrame::dlcToDataLength(frame.dlc);
    for (uint8_t w = 0; w < (data_length + 3) / 4; w++) {
        frame.data_32[w] = __builtin_bswap32(mb[2 + w]);
    }

    /*
     * Reading CAN_TIMER releases the global mailbox lock the hardware took
     * when the descriptor was read. Skipping it freezes the whole mailbox
     * array after the first frame.
     */
    CAN_STAT(can_) = 1U << index;
    (void)CAN_TIMER(can_);

    mb[1] = 0;
    mb[0] = GD32_MDES0_CODE(CAN_MB_RX_STATUS_EMPTY);
    CAN_RFIFOMPF(can_, index) = 0;

    CanRxItem &rx_item = isr_rx_item;
    rx_item.frame = frame;
    rx_item.timestamp_us = timestamp_us;
    rx_item.flags = 0;
    if (add_to_rx_queue(rx_item)) {
        PERF_STATS(stats.rx_received);
    } else {
        PERF_STATS(stats.rx_overflow);
    }
    return true;
}

void CANIface::handleRxInterrupt(uint64_t timestamp_us)
{
    for (uint8_t i = 0; i < NumRxMailboxes; i++) {
        if (readRxMailbox(i, timestamp_us)) {
            had_activity_ = true;
        }
    }

    // release the mailbox lock taken by any descriptor read above
    (void)CAN_TIMER(can_);
}

void CANIface::handleTxMailboxInterrupt(uint8_t index, uint64_t timestamp_us)
{
    volatile uint32_t *mb = mailbox(TxMailboxFirst + index);

    /*
     * ABORT means the frame never reached the bus, any other code means
     * the abort request lost the race. The verdict must be sampled before
     * the mailbox is released.
     */
    const bool txok = GET_MDES0_CODE(mb[0]) != CAN_MB_TX_STATUS_ABORT;

    mb[0] = (mb[0] & ~CAN_MDES0_CODE) | GD32_MDES0_CODE(CAN_MB_TX_STATUS_INACTIVE);

    CanTxItem& txi = pending_tx_[index];
    if (!txi.setup) {
        return;
    }
    had_activity_ = had_activity_ || txok;

#if !defined(HAL_BOOTLOADER_BUILD)
    const uint32_t latency_us = uint32_t(timestamp_us - tx_write_us_[index]);
    if (latency_us > stats.max_tx_latency_us) {
        stats.max_tx_latency_us = latency_us;
    }
#endif

    if (!txok) {
        PERF_STATS(stats.tx_abort);
        txi.setup = false;
        return;
    }

    if (txi.loopback && !txi.pushed) {
        CanRxItem rx_item;
        rx_item.frame = txi.frame;
        rx_item.timestamp_us = timestamp_us;
        rx_item.flags = AP_HAL::CANIface::Loopback;
        add_to_rx_queue(rx_item);
    }
    if (!txi.pushed) {
        txi.pushed = true;
        PERF_STATS(stats.tx_success);
#if !defined(HAL_BOOTLOADER_BUILD)
        stats.last_transmit_us = timestamp_us;
#endif
    }
    txi.setup = false;
}

void CANIface::handleTxInterrupt(uint64_t timestamp_us)
{
    const uint32_t status = CAN_STAT(can_);
    for (uint8_t i = 0; i < NumTxMailboxes; i++) {
        const uint8_t mb_index = TxMailboxFirst + i;
        if ((status & (1U << mb_index)) == 0) {
            continue;
        }
        CAN_STAT(can_) = 1U << mb_index;
        handleTxMailboxInterrupt(i, timestamp_us);
    }
}

void CANIface::signalEventFromISR()
{
    if (sem_handle != nullptr) {
        PERF_STATS(stats.num_events);
        sem_handle->signal_ISR();
    }
}

void CANIface::handleBusOffInterrupt()
{
    const uint32_t errors = CAN_ERR1(can_);
    const bool busoff = (errors & CAN_ERR1_BOF) != 0;
    if (busoff) {
        _detected_bus_off = true;
    }
#if !defined(HAL_BOOTLOADER_BUILD)
    stats.err1_acc |= errors;
    // keep the first failure, but a bus off outranks an earlier lesser one
    if (stats.err1 == 0 || (busoff && (stats.err1 & CAN_ERR1_BOF) == 0)) {
        stats.err0 = CAN_ERR0(can_);
        stats.err1 = errors;
    }
#endif
    CAN_ERR1(can_) = errors & GD32_ERROR_CLEAR_MASK;
    // read back so the clear lands before exception return, else the vector re-enters
    (void)CAN_ERR1(can_);
}

void CANIface::pollErrorFlagsFromISR(void)
{
    /*
     * ERR1.ERRSF latches any bus error since it was last cleared, the
     * equivalent of the LEC/CEL fields used by the STM32 drivers.
     */
    const uint32_t errors = CAN_ERR1(can_);
    if ((errors & CAN_ERR1_ERRSF) == 0) {
        return;
    }
    // ERROVR only records that ERRSF was still pending, it would otherwise stick until bus off
    CAN_ERR1(can_) = CAN_ERR1_ERRSF | CAN_ERR1_ERROVR;
#if !defined(HAL_BOOTLOADER_BUILD)
    PERF_STATS(stats.num_err_int);
    stats.err1_acc |= errors;
    if (stats.err1 == 0) {
        stats.err0 = CAN_ERR0(can_);
        stats.err1 = errors;
    }
#endif

    for (uint8_t i = 0; i < NumTxMailboxes; i++) {
        CanTxItem& txi = pending_tx_[i];
        if (!txi.abort_on_error || txi.aborted || !txi.setup) {
            continue;
        }
        // the abort is only counted once the completion flag confirms it
        abortTxMailbox(i);
        txi.aborted = true;
    }
}

static void handleMsgInterrupt(uint8_t phys_index)
{
    ChibiOS::CANIface *iface = iface_for_peripheral(phys_index);
    if (iface == nullptr) {
        return;
    }
    const uint64_t timestamp_us = AP_HAL::micros64();
    iface->handleRxInterrupt(timestamp_us);
    iface->handleTxInterrupt(timestamp_us);
    iface->pollErrorFlagsFromISR();
    iface->signalEventFromISR();
}

static void handleErrorInterrupt(uint8_t phys_index)
{
    ChibiOS::CANIface *iface = iface_for_peripheral(phys_index);
    if (iface != nullptr) {
        iface->handleBusOffInterrupt();
    }
}

extern "C"
{
#if defined(HAL_CAN_IFACE1_ENABLE)
    CH_IRQ_HANDLER(GD32_CAN0_MSG_HANDLER);
    CH_IRQ_HANDLER(GD32_CAN0_MSG_HANDLER)
    {
        CH_IRQ_PROLOGUE();
        handleMsgInterrupt(0);
        CH_IRQ_EPILOGUE();
    }

    CH_IRQ_HANDLER(GD32_CAN0_BUSOFF_HANDLER);
    CH_IRQ_HANDLER(GD32_CAN0_BUSOFF_HANDLER)
    {
        CH_IRQ_PROLOGUE();
        handleErrorInterrupt(0);
        CH_IRQ_EPILOGUE();
    }
#endif

#if defined(HAL_CAN_IFACE2_ENABLE)
    CH_IRQ_HANDLER(GD32_CAN1_MSG_HANDLER);
    CH_IRQ_HANDLER(GD32_CAN1_MSG_HANDLER)
    {
        CH_IRQ_PROLOGUE();
        handleMsgInterrupt(1);
        CH_IRQ_EPILOGUE();
    }

    CH_IRQ_HANDLER(GD32_CAN1_BUSOFF_HANDLER);
    CH_IRQ_HANDLER(GD32_CAN1_BUSOFF_HANDLER)
    {
        CH_IRQ_PROLOGUE();
        handleErrorInterrupt(1);
        CH_IRQ_EPILOGUE();
    }
#endif

#if defined(HAL_CAN_IFACE3_ENABLE)
    CH_IRQ_HANDLER(GD32_CAN2_MSG_HANDLER);
    CH_IRQ_HANDLER(GD32_CAN2_MSG_HANDLER)
    {
        CH_IRQ_PROLOGUE();
        handleMsgInterrupt(2);
        CH_IRQ_EPILOGUE();
    }

    CH_IRQ_HANDLER(GD32_CAN2_BUSOFF_HANDLER);
    CH_IRQ_HANDLER(GD32_CAN2_BUSOFF_HANDLER)
    {
        CH_IRQ_PROLOGUE();
        handleErrorInterrupt(2);
        CH_IRQ_EPILOGUE();
    }
#endif
} // extern "C"

#endif // defined(GD32H7)
#endif // HAL_NUM_CAN_IFACES

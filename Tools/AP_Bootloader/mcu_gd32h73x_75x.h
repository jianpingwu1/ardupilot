/* MCU tables for GD32H73x/75x */

#if defined(GD32H7)

#define GD32H7_UNKNOWN 0
#define GD32H7_DEVID_0x418 0x418

mcu_des_t mcu_descriptions[] = {
    { GD32H7_UNKNOWN,        "GD32H7???"},
    { GD32H7_DEVID_0x418,    "GD32H73x/75x"},
};

const mcu_rev_t silicon_revs[] = {
    // observed on a real GD32H759I-EVAL board; 'A' is a local placeholder
    // label (not a GigaDevice-published revision letter)
    {0x2212, 'A'},
};

#endif // GD32H7

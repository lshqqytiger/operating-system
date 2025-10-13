enum procpolicy
{
    // derive process policies to child
    PRPO_DERIVE = 0x1,
    // on-off switch for Copy-on-Write
    PRPO_COW = 0x2,

    // default policies
    PRPO_DFL = PRPO_DERIVE | PRPO_COW,
};

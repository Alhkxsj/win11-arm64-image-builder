// Architectural timer acknowledgement after the guest programs CNTV_CVAL_EL0.
// x16 is the ABI intra-procedure-call scratch register. Keep ENABLE unchanged.
// local.py appends a relocated branch back to the original epilogue at done.
.text
mrs x16, cntv_ctl_el0
tbz x16, #0, done
bic x16, x16, #2
msr cntv_ctl_el0, x16
isb
done:

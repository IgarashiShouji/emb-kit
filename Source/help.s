    .section ".rodata"
    .balign 4

    .global help_msg
help_msg:
    .incbin "help.txt"
    .zero 1
    .set _sizeof_help_msg, . - help_msg
    .global help_size
help_size:
    .long _sizeof_help_msg

    .global help_comp
help_comp:
    .incbin "help.txt.compress"
    .set _sizeof_help_comp, . - help_comp
    .global help_comp_size
help_comp_size:
    .long _sizeof_help_comp

    .balign 4
    .global test_comp
test_comp:
    .incbin "test.compress"
    .set _sizeof_test_comp, . - test_comp
    .balign 4
    .global test_comp_size
test_comp_size:
    .long _sizeof_test_comp

    .balign 4
    .global scripts_comp
scripts_comp:
    .incbin "scripts.compress"
    .set _sizeof_scripts_comp, . - scripts_comp
    .balign 4
    .global scripts_comp_size
scripts_comp_size:
    .long _sizeof_scripts_comp

    .balign 4
    .global license_comp
license_comp:
    .incbin "license.compress"
    .set _sizeof_license_comp, . - license_comp
    .balign 4
    .global license_comp_size
license_comp_size:
    .long _sizeof_license_comp

    /* 32-bit Windows (make winxp: --defsym LEADING_UNDERSCORE=1): C names have a leading underscore */
    .ifdef LEADING_UNDERSCORE
    .global _help_msg
    .set _help_msg, help_msg
    .global _help_size
    .set _help_size, help_size
    .global _help_comp
    .set _help_comp, help_comp
    .global _help_comp_size
    .set _help_comp_size, help_comp_size
    .global _test_comp
    .set _test_comp, test_comp
    .global _test_comp_size
    .set _test_comp_size, test_comp_size
    .global _scripts_comp
    .set _scripts_comp, scripts_comp
    .global _scripts_comp_size
    .set _scripts_comp_size, scripts_comp_size
    .global _license_comp
    .set _license_comp, license_comp
    .global _license_comp_size
    .set _license_comp_size, license_comp_size
    .endif

    .section ".text"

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

    .section ".text"

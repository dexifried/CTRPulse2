.section .rodata
.balign 4
.global pulse_font
pulse_font:
.incbin "font.bin"
.balign 4
.global samsung_ir
samsung_ir:
.incbin "remotes/Samsung.ir"
.byte 0
.global lg_ir
lg_ir:
.incbin "remotes/LG.ir"
.byte 0
.global tv_ir
tv_ir:
.incbin "vendor/assets/tv.ir"
.byte 0
.global audio_ir
audio_ir:
.incbin "vendor/assets/audio.ir"
.byte 0
.global projector_ir
projector_ir:
.incbin "vendor/assets/projector.ir"
.byte 0
.global ac_ir
ac_ir:
.incbin "vendor/assets/ac.ir"
.byte 0

| assets.s — все ресурсы одним блоком
    .section .assets,"a"
    .globl assets_data
assets_data:
    .incbin "build/assets.bin"

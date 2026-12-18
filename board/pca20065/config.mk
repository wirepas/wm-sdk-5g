# Mcu of the board
MCU_FAMILY=nrf
MCU=nrf91
MCU_SUB=61

radio=nrf9161

# Hardware capabilities of the board
## Is 32kHz crystal mounted on the board.
board_hw_crystal_32k=no
## Is DCDC used on this board.
board_hw_dcdc=yes

SUPPORTED_DECT_BANDS := 1 4

# Board specific memory areas, relative to this folder. Areas defined in it
# override areas with the same name in the default _wp.ini and _app.ini files
INI_FILE_CUSTOM ?= # memarea_config_custom.ini


/* LumiWatt 1 MB Flash Layout (ESP-01S)
 * 0x000000 - 0x000FFF (  4 KB) : eboot bootloader
 * 0x001000 - 0x0F6FFF (984 KB) : Firmware & OTA staging (stops at 0x402F7000)
 * 0x0F7000 - 0x0F8FFF (  8 KB) : Config-Storage (2x 4 KB Ping-Pong + CRC32)
 * 0x0F9000 - 0x0FAFFF (  8 KB) : Reserved (unused, formerly 24h-History-Storage)
 * 0x0FB000 - 0x0FFFFF ( 20 KB) : ESP8266 SDK / RF calibration
 */

MEMORY
{
  dport0_0_seg :                        org = 0x3FF00000, len = 0x10
  dram0_0_seg :                         org = 0x3FFE8000, len = 0x14000
  irom0_0_seg :                         org = 0x40201010, len = 0xf5ff0
}

PROVIDE ( _FS_start = 0x402F7000 );
PROVIDE ( _FS_end = 0x402F7000 );
PROVIDE ( _FS_page = 0x0 );
PROVIDE ( _FS_block = 0x0 );
PROVIDE ( _EEPROM_start = 0x402FB000 );
/* Deprecated aliases kept for SDK compatibility */
PROVIDE ( _SPIFFS_start = 0x402F7000 );
PROVIDE ( _SPIFFS_end = 0x402F7000 );
PROVIDE ( _SPIFFS_page = 0x0 );
PROVIDE ( _SPIFFS_block = 0x0 );

INCLUDE "local.eagle.app.v6.common.ld"

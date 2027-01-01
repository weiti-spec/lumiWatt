/* LumiWatt 512 KB Flash Layout (ESP-01 Classic)
 * 0x000000 - 0x000FFF (  4 KB) : eboot bootloader
 * 0x001000 - 0x076FFF (472 KB) : Firmware (stops at 0x40277000)
 * 0x077000 - 0x078FFF (  8 KB) : Config-Storage (2x 4 KB Ping-Pong + CRC32)
 * 0x079000 - 0x07AFFF (  8 KB) : Reserved (unused, formerly 24h-History-Storage)
 * 0x07B000 - 0x07FFFF ( 20 KB) : ESP8266 SDK / RF calibration
 */

MEMORY
{
  dport0_0_seg :                        org = 0x3FF00000, len = 0x10
  dram0_0_seg :                         org = 0x3FFE8000, len = 0x14000
  irom0_0_seg :                         org = 0x40201010, len = 0x75ff0
}

PROVIDE ( _FS_start = 0x40277000 );
PROVIDE ( _FS_end = 0x40277000 );
PROVIDE ( _FS_page = 0x0 );
PROVIDE ( _FS_block = 0x0 );
PROVIDE ( _EEPROM_start = 0x4027B000 );
/* Deprecated aliases kept for SDK compatibility */
PROVIDE ( _SPIFFS_start = 0x40277000 );
PROVIDE ( _SPIFFS_end = 0x40277000 );
PROVIDE ( _SPIFFS_page = 0x0 );
PROVIDE ( _SPIFFS_block = 0x0 );

INCLUDE "local.eagle.app.v6.common.ld"

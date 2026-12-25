#ifndef TMOTOR_DISPLAY_H
#define TMOTOR_DISPLAY_H

// Native Tasmota uDisplay (model 17), LILYGO factory's SSD1306 64X32_1F.
// I2C1 uses configured SCL/SDA (confirmed on this board: 21/22); no reset pin.
// Page addressing matches uDisplay's page-by-page framebuffer writer.
// 64 visible columns are centered in 128-column RAM: offset 0x20.
// Enabled only by the user's Option A3 marker. Filesystem descriptors take priority.
#ifndef DSP_ROM_DESC
#define DSP_ROM_DESC \
  ":H,SSD1306_64x32,64,32,1,I2C1,3c,*,*,-1\n" \
  ":S,0,1,1,0,0,0\n" \
  ":I\n" \
  "AE\nD5,80\nA8,1F\nD3,00\n40\n8D,14\n20,02\n" \
  "A1\nC8\nDA,12\n81,CF\nD9,22\nDB,00\n2E\nA4\nA6\nAF\n" \
  ":o,AE\n:O,AF\n:D,81\n:A,00,10,40,00,20,00,00\n:i,A6,A7\n#\n"
#endif
#endif

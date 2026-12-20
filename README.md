# Explanation

This is the version 2 of my UC8253 Driver, written in mind with Arduino.h framework. This is tested on an esp-devkit Wroom 32, N16r8 microcontroller. Version 1 of this driver had screen fading issues right after a full refresh, due to there not being a soft reset. Version one also had a broken partial refresh. 

This version abandons the partial/full refresh distinction. Simply write to the framebuffer using the provided methods listed below and then send using the ```partial_refresh()``` method. It is recommended to call ```clear()``` in-between partial refreshes to reduce screen graying and ghosting issues typical of E-INK displays. 

# Basic Operating procedure:

```cpp
#include "UC8253-Driver-V2/UC8253.hpp"
#include "UC8253-Driver-V2/fonts.hpp"

#define EP_BUSY 1
#define EP_RES	2
#define EP_DC	42
#define EP_CS	41
#define EP_SCK	40
#define EP_SDA	39

#define EP_BUSY 1
#define EP_RES	2
#define EP_DC	42
#define EP_CS	41
#define EP_SCK	40
#define EP_SDA	39

#define FAIL_DELAY(TEST_STATEMENT, FAILMSG) \
	do {\
		if (!(TEST_STATEMENT)) {\
			if (!Serial) Serial.begin(115200);\
			while (1) {\
				Serial.printf("%s\n",FAILMSG);\
				delay(1000);\
			} \
		}\
	} while (0)

UC8253 *scr=new UC8253(EP_SDA, EP_SCK, EP_CS, EP_DC, EP_RES, EP_BUSY, WIDTH, HEIGHT, EP_BAUD, new SPIClass(HSPI));

void setup(void) {
	FAIL_DELAY(scr->start(SPISettings(SPI_MAX_W_SPEED, SPI_DATA_ORDER, SPI_DATAMODE)), "start\n"); /* Starts transfer sequence */

  FAIL_DELAY(scr->clear(), "Clear\n"); /* Clearing the screen, aka full refresh */
	scr->printf(0, 0, BLACK, FONT_SEL_F(pearlbasic, 8), 8, (char *)"Hello World"); /* Editing the framebuffer. Refer to the header file for all editing methods. */

	FAIL_DELAY(scr->partial_refresh(), "ref"); /* Send the fb to the device as a partial update */

	FAIL_DELAY(scr->end(), "end"); /* End transmission sequence.*/
}

void loop(void) {
... /* Put your code here */
}

```

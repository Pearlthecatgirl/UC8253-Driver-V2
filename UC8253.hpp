#define TRUE 1
#define FALSE 0

#define WAIT_FAILURE(waiter)\
	do {\
		if (!waitBusy()) {\
			if (!Serial) Serial.begin(baud);\
			Serial.printf("Waiting for \"%s\" timed out, line (%d)\n", waiter, __LINE__);\
			return false;\
		}\
	} while(0)

#define ASSERT(predicate, msg)\
	do {\
		if (!(predicate)) {\
			if (!Serial) Serial.begin(baud);\
			while (1) {\
				Serial.printf("%s, line (%d)", (msg), __LINE__);\
				delay(100);\
			}\
		}\
	} while(0)

class UC8253 {
	public:
		UC8253(const uint8_t sda, const uint8_t scl, const uint8_t cs, const uint8_t dc, const uint8_t res, 
				const uint8_t busy, const uint16_t width, const uint16_t height, SPIClass *scrSPI) : sda(sda), scl(scl), cs(cs), 
		dc(dc), res(res), busy(busy), width(width), height(height), scrSPI(scrSPI){
			pinMode(busy, INPUT);
			pinMode(res, OUTPUT);
			pinMode(cs, OUTPUT);
			pinMode(dc, OUTPUT);
			baud=115200; /*default init*/
			power_is_on=false;
			upside_down=false;

			fbsiz=(width>>3)*height;
			fb=(uint8_t*)malloc(sizeof(uint8_t)*fbsiz);
			oldfb=(uint8_t*)malloc(sizeof(uint8_t)*fbsiz);
			if (!fb || !oldfb) {
				if (!Serial) Serial.begin(baud);
				while (1) {
					Serial.printf("fb/oldfb allocation failed\n");
					delay(1000);
				}
			}
		}
		bool begin(const SPISettings settings, const uint64_t baud=115200) {
			if (!Serial) {Serial.begin(baud);}
			scrSPI->begin(scl, -1, sda, cs); /* No miso line, data should be sent back via SDA? fake spi and all */
			scrSPI->beginTransaction(settings);

			/* HW reset sequence */
			if (!HWReset()) return false;

			/* SW reset sequence */
			command(PSR);
			data(0xd7);
			data(0x0e);

			panelSetting();

			resolutionSetting();
			return true;
		}
		//bool clear(const uint8_t value) {
		//	uint16_t i;
		//	command(CDI);
		//	data(0x97);

		//	command(DTM1); /* DTM1 -> 0x10, DTM2 -> 0x13 */
		//	for (i=0;i<fbsiz;i++) data(value);

		//	command(DTM2); 
		//	for (i=0;i<fbsiz;i++) data(value);

		//	if (!powerOn()) return false;
		//	command(DRF);
		//	WAIT_FAILURE("Refresh Sequence");
		//	if (!powerOff()) return false;

		//	return true;
		//}
	private:
		SPIClass *scrSPI;
		uint8_t *fb, *oldfb;
		uint8_t sda, scl, cs, dc, res, busy; 
		bool power_is_on, upside_down;
		uint16_t width, height;
		size_t fbsiz;
		uint64_t baud;
		typedef enum {PSR=0x00,PWR=0x01,POF=0x02,PFS=0x03,PON=0x04,PMES=0x05,BTST=0x06,DSLP=0x07,DTM1=0x10,DSP=0x11,DRF=0x12,DTM2=0x13,AUTO=0x17,LUTC=0x20,LUTWW=0x21,LUTKW=0x22,LUTWK=0x23,LUTKK=0x24,LUTOPT=0x2A,PLL=0x30,TSC=0x40,TSE=0x41,TSW=0x42,TSR=0x43,PBC=0x44,CDI=0x50,LPD=0x51,TCON=0x60,TRES=0x61,GSST=0x65,REV=0x70,FLG=0x71,CRC=0x72,AMV=0x80,VV=0x81,VDCS=0x82,PTL=0x90,PTIN=0x91,PTOUT=0x92,PGM=0xA0,APG=0xA1,ROTP=0xA2,CCSET=0xE0,PWS=0xE3,LVSEL=0xE4,TSSET=0xE5
		} command_t;
		void setfb(const uint8_t value) {
			memset(fb, value, fbsiz);
		}
		void setfb(const uint8_t value, const size_t start, const size_t size) {
			memset(fb+start, value, size);
		}
		bool powerOn(void) {
			if (power_is_on==false) {
				command(PON);
				WAIT_FAILURE("Power ON Sequence");
				power_is_on=true;
				return true;
			} else {
				return false;
			}
		}
		bool powerOff(void) {
			if (power_is_on==true) {
				command(POF);
				WAIT_FAILURE("Power OFF Sequence");
				power_is_on=false;
				return true;
			} else {
				return false;
			}
		}
		void data(const uint8_t data) {
			digitalWrite(dc, HIGH);
			digitalWrite(cs, LOW);
			scrSPI->transfer(data);
			digitalWrite(cs, HIGH);
		}
		void command(const uint8_t cmd) {
			digitalWrite(dc, LOW);
			digitalWrite(cs, LOW);
			scrSPI->transfer(cmd);
			digitalWrite(cs, HIGH);
		}
		void resolutionSetting(void) {
			ASSERT(height<=480, "Height exceeded max (480)");
			ASSERT(width<=240, "Width exceeded max (240)");

			command(TRES);
			data((width-1)>>3); /**/
			data(height>>8); /* Take MSB*/
			data(((height-1)&0xff)); /* I think this is correct */
		}
		bool HWReset(void) {
			digitalWrite(res, LOW);
			delay(10);
			digitalWrite(res, HIGH);
			delay(10);
			digitalWrite(res, LOW);
			WAIT_FAILURE("HW RESET SEQUENCE");

			return true;
		}
		void panelSetting(void) {
			uint8_t byte1; /* most args don't reach more than 4 bytes*/
			/* Startup configuration */
			ASSERT(height<=480, "Height exceeded max (480)");
			ASSERT(width<=240, "Width exceeded max (240)");
			if (height<240) {
				byte1=0b00;
			} else if (height<320) {
				byte1=0b01;
			} else if (height<400) {
				byte1=0b10;
			} else {
				byte1=0b11;
			}
			byte1=(((((((byte1<<2)|0b1)<<1)|0b1)<<1)|0b1)<<2); /* REG (lut selection), KW/R*/
			if (upside_down) byte1=byte1|0b11; /*UD/SHL*/
			byte1=((byte1<<1)|0b1)<<1; /*SHD_N, RST_N = 0*/

			command(PSR);
			data(byte1);
			data(0x8D);
		}
		bool waitBusy(uint32_t wait=10000) {
			uint32_t start=millis();
			/* BUSY is active LOW */
			while (digitalRead(busy)==LOW) {
				if (millis()-start>wait) return false;
				delay(100);
			}
			return true;
		}
};

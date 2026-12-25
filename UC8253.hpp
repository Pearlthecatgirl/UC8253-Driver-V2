#include <SPI.h>
#include <Arduino.h>

#include "fonts.hpp"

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
		if (predicate==false) {\
			if (!Serial) {Serial.begin(baud);delay(1000);}\
			Serial.printf("%s, line (%d)\n", (msg), __LINE__);\
			return false;\
		}\
	} while(0)

#define WHITE 0x00
#define BLACK 0xff
#define TRUE 1
#define FALSE 0

class UC8253 {
	public:
		UC8253(const uint8_t sda, const uint8_t scl, const uint8_t cs, const uint8_t dc, const uint8_t res, const uint8_t busy, const uint32_t width, const uint32_t height, const uint32_t baud, SPIClass *scrSPI) : sda(sda), scl(scl), cs(cs), dc(dc), res(res), busy(busy), width(width), height(height), baud(baud), scrSPI(scrSPI) {
			fbsiz=width*height/8;
			if(!Serial)Serial.begin(baud);
			fb=(uint8_t*)malloc(sizeof(uint8_t)*fbsiz);
			oldfb=(uint8_t*)malloc(sizeof(uint8_t)*fbsiz);
			memset(fb, 0x00, fbsiz);
			memset(oldfb, 0x00, fbsiz);

			pinMode(busy, INPUT);
			pinMode(res, OUTPUT);
			pinMode(cs, OUTPUT);
			pinMode(dc, OUTPUT);
			deep_sleep=false;
			upside_down=false;
			rotated=false;
			this->max_string_size=(fbsiz/8);
		}
		bool start(SPISettings settings) {
			digitalWrite(cs, HIGH);
			digitalWrite(dc, HIGH);
			digitalWrite(res, HIGH);

			scrSPI->begin(scl, -1, sda, cs); 
			scrSPI->beginTransaction(settings);
			return true;
		}
		bool end(void) {
			sleep();
			scrSPI->endTransaction();
			scrSPI->end();
			return true;
		}
		bool partial_refresh(void) {
			size_t i, j;
			if (!hwreset()) return false;
			sendconfig(true);
			setPartialWin(0, 0, 240, 415);
			command(PTIN);
			command(DTM2);
			if (!waitBusy()) return false;

			/* refactor this later TODO! */

			//if (!upside_down ) data(0xaa); /* padding at the start*/

			if (upside_down && !rotated) {
				for (i=0, j=0;i<fbsiz;i++,j++) {
					if (j==(width>>3)) {
						j=0;
						data(0xaa);/* screen padding?*/
					}
					data(fb[i]);
				}
			} else if (!upside_down && !rotated) {
				data(0xaa);
				for (i=0, j=0;i<fbsiz;i++,j++) {
					if (j==(width>>3)) {
						j=0;
						data(0xaa);/* screen padding?*/
					}
					data(fb[i]);
				}
			} else if (upside_down && rotated) {
				size_t k,l;
				for (k=0;k<height;k++) {
					for (l=(width>>3)-1;l>0;l--) {
						data(flip_byte(fb[k*(width>>3)+l]));
					}
					data(flip_byte(fb[k*(width>>3)]));
					data(0xaa);
				}
			} else if (!upside_down && rotated) {
				for (i=0, j=0;i<fbsiz;i++,j++) {
					if (j==(width>>3)) {
						j=0;
						data(0xaa);/* screen padding?*/
					}
					data(fb[i]);
				}
			}

			if (!refresh()) return false;
			command(PTOUT);
			if (!sleep()) return false;

			return true;
		}
		void set_upside_down(bool upside_down) {this->upside_down=upside_down;}
		bool get_upside_down(bool) {return this->upside_down;}
		void set_rotated(bool rotated) {this->rotated=rotated;}
		bool get_rotated(bool) {return this->rotated;}
		bool clear(const uint8_t byte=0xff) {
			if (!memset(fb, byte, fbsiz)) return false;
			else return true;
		}
		bool full_refresh(void) {
			size_t i, j, k, l;
			ASSERT(hwreset(), "hw reset failed\n");
			command(DTM2);
			ASSERT(waitBusy(), "waitbusy failed\n"); /* Clear the bg */
			if (upside_down && !rotated) {
				for (i=0;i<fbsiz;i++) data(fb[i]);
			} else if (!upside_down && !rotated) {
				for (k=0;k<height;k++) {
					for (l=(width>>3)-1;l>0;l--) data(flip_byte(fb[k*(width>>3)+l]));
					data(flip_byte(fb[k*(width>>3)]));
				}
			} else if (upside_down && rotated) {
				for (k=0;k<height;k++) {
					for (l=(width>>3)-1;l>0;l--) data(flip_byte(fb[k*(width>>3)+l]));
					data(flip_byte(fb[k*(width>>3)]));
				}
			} else if (!upside_down && rotated) {
				for (i=0;i<fbsiz;i++) data(fb[i]);
			}

			command(DTM1);
			ASSERT(waitBusy(), "waitbusy failed\n"); /* Clear the bg */
			if (upside_down && !rotated) {
				for (i=0;i<fbsiz;i++) data(oldfb[i]);
			} else if (!upside_down && !rotated) {
				for (k=0;k<height;k++) {
					for (l=(width>>3)-1;l>0;l--) data(flip_byte(oldfb[k*(width>>3)+l]));
					data(flip_byte(oldfb[k*(width>>3)]));
				}
			} else if (upside_down && rotated) {
				for (k=0;k<height;k++) {
					for (l=(width>>3)-1;l>0;l--) data(flip_byte(oldfb[k*(width>>3)+l]));
					data(flip_byte(oldfb[k*(width>>3)]));
				}
			} else if (!upside_down && rotated) {
				for (i=0;i<fbsiz;i++) data(oldfb[i]);
			}

			sendconfig(false);
			ASSERT(refresh(), "refresh\n");
			ASSERT(sleep(), "sleep\n");
			memcpy(oldfb, fb, fbsiz);
			return true;
		}
		void pixel(const uint16_t x, const uint16_t y, const uint8_t bool_value) {
			uint16_t ix=(rotated ? y : x), iy=(rotated ? x : y);
			uint8_t tmpbuf=flip_byte(fb[iy*(width>>3)+(ix>>3)]);
			tmpbuf=(tmpbuf&~(1<<(ix%8)))|((!!bool_value)<<(ix%8));
			fb[iy*(width>>3)+(ix>>3)]=flip_byte(tmpbuf);
		}
		void rect(const uint16_t x, const uint16_t y, const uint16_t w, const uint16_t h, const uint8_t bool_value) {
			uint16_t i,j;
			for (i=y;i<y+h;i++) {
				for (j=x;j<x+w;j++) {
					pixel(j, i, !!bool_value);
				}
			}
		}
		void drawChar(const uint16_t x, const uint16_t y, uint8_t bool_value, const uint8_t *bm, const size_t size) {
			bitmap(x, y, (size>>3), size, !!bool_value, bm); /* x / 8 -> for the byte width */
		}
		template <size_t COLS>
			void nprintf(const size_t n, const size_t x, const size_t y, const uint8_t bool_value, const uint8_t bm_map[][COLS], const size_t size, const char *fmt, ...)  {
				char pstring[this->max_string_size];
				va_list args;
				char c;
				size_t cx=x, cy=y, i=0, rw=(rotated ? height : width), rh=(rotated ? width : height);

				va_start(args, fmt);
				vsprintf(pstring, fmt, args);
				va_end(args);

				while ((c=*(pstring+i++))!=0) {
					if (cx>=rw) {
						cx=0;
						cy+=size;
					}
					if (cy>=rh) return; /* Ignore all else */
					if (i>=n) return;
					if ((uint8_t)c<(uint8_t)' ') {
						switch ((uint8_t)c) {
							case (uint8_t)'\0':
								return;
							case (uint8_t)'\n':
								cy+=size;
								cx=0;
								break;
							case (uint8_t)'\t':
								cx+=size<<1;
								break;
							case (uint8_t)'\r':
								cx=0;
								break;
							default: break;
						}
					} else if ((uint8_t)c<=(uint8_t)'~') {
						drawChar(cx, cy, !!bool_value, FONT_SEL_C(bm_map, c), size);
						cx+=size;
					} else continue; /* ignore everything else for now */
				}
			}


		template <size_t COLS>
			void printf(const size_t x, const size_t y, const uint8_t bool_value, const uint8_t bm_map[][COLS], const size_t size, const char *fmt, ...)  {
				char pstring[this->max_string_size];
				va_list args;
				char c;
				size_t cx=x, cy=y, i=0, rw=(rotated ? height : width), rh=(rotated ? width : height);

				va_start(args, fmt);
				vsprintf(pstring, fmt, args);
				va_end(args);

				while ((c=*(pstring+i++))!=0) {
					if (cx>=rw) {
						cx=0;
						cy+=size;
					}
					if (cy>=rh) return; /* Ignore all else */

					if ((uint8_t)c<(uint8_t)' ') {
						switch ((uint8_t)c) {
							case (uint8_t)'\0':
								return;
							case (uint8_t)'\n':
								cy+=size;
								cx=0;
								break;
							case (uint8_t)'\t':
								cx+=size<<1;
								break;
							case (uint8_t)'\r':
								cx=0;
								break;
							default: break;
						}
					} else if ((uint8_t)c<=(uint8_t)'~') {
						drawChar(cx, cy, !!bool_value, FONT_SEL_C(bm_map, c), size);
						cx+=size;
					} else continue; /* ignore everything else for now */
				}
			}
		uint8_t *fb, *oldfb;
	private:
		SPIClass *scrSPI;
		uint8_t sda, scl, cs, dc, res, busy;
		uint32_t width, height;
		size_t fbsiz, max_string_size;
		uint64_t baud;
		bool deep_sleep, upside_down, rotated;
		typedef enum {PSR=0x00,PWR=0x01,POF=0x02,PFS=0x03,PON=0x04,PMES=0x05,BTST=0x06,DSLP=0x07,DTM1=0x10,DSP=0x11,DRF=0x12,DTM2=0x13,AUTO=0x17,LUTC=0x20,LUTWW=0x21,LUTKW=0x22,LUTWK=0x23,LUTKK=0x24,LUTOPT=0x2A,PLL=0x30,TSC=0x40,TSE=0x41,TSW=0x42,TSR=0x43,PBC=0x44,CDI=0x50,LPD=0x51,TCON=0x60,TRES=0x61,GSST=0x65,REV=0x70,FLG=0x71,CRC=0x72,AMV=0x80,VV=0x81,VDCS=0x82,PTL=0x90,PTIN=0x91,PTOUT=0x92,PGM=0xA0,APG=0xA1,ROTP=0xA2,CCSET=0xE0,PWS=0xE3,LVSEL=0xE4,TSSET=0xE5} cmd_t;
		bool hwreset(void) {
			digitalWrite(res, HIGH);
			delay(10);
			digitalWrite(res, LOW);
			delay(10);
			digitalWrite(res, HIGH);
			delay(20);
			return waitBusy();
		}
		void command(const uint8_t cmd) {
			if (!scrSPI) return; /* just fail silently */

			digitalWrite(dc, LOW);
			digitalWrite(cs, LOW);
			scrSPI->transfer(cmd);
			digitalWrite(cs, HIGH);
		}
		void data(const uint8_t dat) {
			if (!scrSPI) return; /* just fail silently */

			digitalWrite(dc, HIGH);
			digitalWrite(cs, LOW);
			scrSPI->transfer(dat);
			digitalWrite(cs, HIGH);
		}
		void bitmap(const size_t x, const size_t y, const size_t bytew, const size_t h, const uint8_t bool_value, const uint8_t *bm) {
			size_t r, c;
			uint8_t b;
			for (r=0;r<h;r++) {
				for (c=0;c<bytew;c++) {
					/*current byte: bm[r*bytew+c]*/
					for (b=0;b<8;b++) {
						/* Colour (C) and Bitness (B)
						 * C(1) = WHITE, C(0) = BLACK
						 * B(1) = HIGH,  B(0) = LOW
						 * C B Output 
						 * 0 0 1 : Low bit with black, is white
						 * 0 1 0 : High bit with black is black
						 * 1 0 0 : low bit with white is black
						 * 1 1 1 : high bit with white is white
						 * equiv to ~(C^B)
						 * equiv to !C != !B
						 *
						 * */
						if (c>this->width) continue;
						if (r>this->height) return;
						if (((!!bool_value)!=WHITE) != (((bm[r*bytew+c] & (0x80 >> b))>>(7-b))!=1)) {
							pixel(x+b+(c*8), y+r, 1);
						} else {
							pixel(x+b+(c*8), y+r, 0);
						}
						// Old: pixel(x+b+(c*8), y+r, ((bm[r*bytew+c] & (0x80 >> b))>>(7-b)));
					}
				}
			}
		}
		bool refresh(void) {
			command(PON);
			ASSERT(waitBusy(), "Power On\n");
			delay(20);

			command(DRF);
			ASSERT(waitBusy(), "Display refresh\n");
			delay(20);

			command(POF);
			ASSERT(waitBusy(), "Power Off\n");
			delay(20);
			return true;
		}
		bool waitBusy(const unsigned long int threshold=10000) {
			unsigned long int start=millis();
			if (digitalRead(busy)==HIGH) { /* maybe its not low yet*/
				delay(10);
				if (digitalRead(busy)==HIGH) { /* maybe its not low yet*/
					return true;
				}
			}
			while (millis()-start<threshold) {
				if (digitalRead(busy)==HIGH) return true;
				delay(10);
			}
			return false;
		}
		bool sleep(void) {
			if (!deep_sleep) {
				if (!waitBusy()) return false;
				command(DSLP);
				data(0xA5);
				deep_sleep=true;
			}
			return true;
		}
		void setPartialWin(const uint32_t x, const uint32_t y, const uint32_t ex, const uint32_t ey) {
			command(PTL);
			data((x&0xf8)|0x7);
			data((ex&0xf8)|0x7);

			data(y>>8);
			data(y&0xff);
			data(ey>>8);
			data(ey&0xff);
			data(0x00);
		}
		bool sendconfig(const bool partial_refresh=false) {
			uint8_t byte1=0b11010;
			command(PSR);

			if (upside_down) byte1++;
			byte1=byte1<<1;
			if (rotated || !rotated && upside_down) byte1++;
			byte1=byte1<<2;
			byte1=byte1+3;
			data(byte1);
			data(0x0e);

			command(TRES);
			data(width&0xf7);
			data(height>>8);
			data(height&0xff);

			if (!partial_refresh) {
				command(0x50);
				data(0xc7);
			} else {
				command(0xE0);
				data(0x02);
				command(0xE5);
				data(0x6E);
				command(0x50);
				data(0xE7);
			}
			return true;
		}
		uint8_t flip_byte(uint8_t byte) {
			uint8_t LUT[]={
				0x00, 0x80, 0x40, 0xC0, 0x20, 0xA0, 0x60, 0xE0, 0x10, 0x90, 0x50, 0xD0, 0x30, 0xB0, 0x70, 0xF0, 
				0x08, 0x88, 0x48, 0xC8, 0x28, 0xA8, 0x68, 0xE8, 0x18, 0x98, 0x58, 0xD8, 0x38, 0xB8, 0x78, 0xF8, 
				0x04, 0x84, 0x44, 0xC4, 0x24, 0xA4, 0x64, 0xE4, 0x14, 0x94, 0x54, 0xD4, 0x34, 0xB4, 0x74, 0xF4, 
				0x0C, 0x8C, 0x4C, 0xCC, 0x2C, 0xAC, 0x6C, 0xEC, 0x1C, 0x9C, 0x5C, 0xDC, 0x3C, 0xBC, 0x7C, 0xFC, 
				0x02, 0x82, 0x42, 0xC2, 0x22, 0xA2, 0x62, 0xE2, 0x12, 0x92, 0x52, 0xD2, 0x32, 0xB2, 0x72, 0xF2, 
				0x0A, 0x8A, 0x4A, 0xCA, 0x2A, 0xAA, 0x6A, 0xEA, 0x1A, 0x9A, 0x5A, 0xDA, 0x3A, 0xBA, 0x7A, 0xFA,
				0x06, 0x86, 0x46, 0xC6, 0x26, 0xA6, 0x66, 0xE6, 0x16, 0x96, 0x56, 0xD6, 0x36, 0xB6, 0x76, 0xF6, 
				0x0E, 0x8E, 0x4E, 0xCE, 0x2E, 0xAE, 0x6E, 0xEE, 0x1E, 0x9E, 0x5E, 0xDE, 0x3E, 0xBE, 0x7E, 0xFE,
				0x01, 0x81, 0x41, 0xC1, 0x21, 0xA1, 0x61, 0xE1, 0x11, 0x91, 0x51, 0xD1, 0x31, 0xB1, 0x71, 0xF1,
				0x09, 0x89, 0x49, 0xC9, 0x29, 0xA9, 0x69, 0xE9, 0x19, 0x99, 0x59, 0xD9, 0x39, 0xB9, 0x79, 0xF9, 
				0x05, 0x85, 0x45, 0xC5, 0x25, 0xA5, 0x65, 0xE5, 0x15, 0x95, 0x55, 0xD5, 0x35, 0xB5, 0x75, 0xF5,
				0x0D, 0x8D, 0x4D, 0xCD, 0x2D, 0xAD, 0x6D, 0xED, 0x1D, 0x9D, 0x5D, 0xDD, 0x3D, 0xBD, 0x7D, 0xFD,
				0x03, 0x83, 0x43, 0xC3, 0x23, 0xA3, 0x63, 0xE3, 0x13, 0x93, 0x53, 0xD3, 0x33, 0xB3, 0x73, 0xF3, 
				0x0B, 0x8B, 0x4B, 0xCB, 0x2B, 0xAB, 0x6B, 0xEB, 0x1B, 0x9B, 0x5B, 0xDB, 0x3B, 0xBB, 0x7B, 0xFB,
				0x07, 0x87, 0x47, 0xC7, 0x27, 0xA7, 0x67, 0xE7, 0x17, 0x97, 0x57, 0xD7, 0x37, 0xB7, 0x77, 0xF7, 
				0x0F, 0x8F, 0x4F, 0xCF, 0x2F, 0xAF, 0x6F, 0xEF, 0x1F, 0x9F, 0x5F, 0xDF, 0x3F, 0xBF, 0x7F, 0xFF
			};
			return LUT[byte];
		}
};

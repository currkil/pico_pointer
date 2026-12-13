/*!
	@file     ST7789_TFT.cpp
	@author   Gavin Lyons
	@brief    Source file for ST7789_TFT_PICO library. 
			Contains driver methods for ST7789_TFT display 
	@note  See URL for full details.https://github.com/gavinlyonsrepo/ST7789_TFT_PICO
		
*/

#include "ST7789_TFT.hpp"
 
/*!
	@brief Constructor for class ST7789_TFT
*/
ST7789_TFT :: ST7789_TFT(){}

/*!
	@brief : Init Hardware SPI
*/
void ST7789_TFT::TFTHWSPIInitialize(void)
{
	spi_init(_pspiInterface, _speedSPIKHz * 1000); // Initialize SPI port 
	// Initialize SPI pins : clock and data
	TFT_SDATA_SPI_FUNC;
	TFT_SCLK_SPI_FUNC;

    // Set SPI format
    // SPI 模式 3 (CPOL=1 / CPHA=1) ：与中景园 1.54" IPS 厂商例程 SPI_CPOL_High + SPI_CPHA_2Edge 一致
    // ST7789 同时支持模式 0 和模式 3 ，但这块屏实测按模式 3 走最稳
    spi_set_format( _pspiInterface,   // SPI instance
                    8,      // Number of bits per transfer
                    SPI_CPOL_1,      // Polarity (CPOL)
                    SPI_CPHA_1,      // Phase (CPHA)
                    SPI_MSB_FIRST);

}

/*!
	@brief: Call when powering down TFT
	@note  Will switch off SPI 
*/
void ST7789_TFT ::TFTPowerDown(void)
{
	TFTenableDisplay(false);
	TFT_DC_SetLow;
	TFT_RST_SetLow;
	TFT_CS_SetLow;
	if (_hardwareSPI == true) {
		spi_deinit(_pspiInterface);
	}else{
		TFT_SCLK_SetLow;
		TFT_SDATA_SetLow;
	}
}

/*!
	@brief: Method for Hardware Reset pin control
*/
void ST7789_TFT ::TFTResetPIN() {
	TFT_RST_SetDigitalOutput;
	TFT_RST_SetHigh;
	TFT_MILLISEC_DELAY(10);
	TFT_RST_SetLow;
	TFT_MILLISEC_DELAY(10);
	TFT_RST_SetHigh;
	TFT_MILLISEC_DELAY(10);
}

/*!
	@brief  sets up TFT GPIO
	@param rst reset GPIO 
	@param dc data or command GPIO.
	@param cs chip select GPIO 
	@param sclk Data clock GPIO  
	@param din Data to TFT GPIO 
*/
void ST7789_TFT ::TFTSetupGPIO(int8_t rst, int8_t dc, int8_t cs, int8_t sclk, int8_t din)
{
	_TFT_SDATA = din;
	_TFT_SCLK = sclk;
	_TFT_RST= rst;
	_TFT_DC = dc;
	_TFT_CS = cs;

	TFT_SDATA_INIT; 
	TFT_SCLK_INIT; 
	TFT_RST_INIT;
	TFT_DC_INIT; 
	TFT_CS_INIT; 
}

/*!
	@brief init routine for ST7789 controller
*/
void ST7789_TFT::TFTST7789Initialize() {
	TFTResetPIN();
	TFT_DC_SetDigitalOutput;
	TFT_DC_SetLow;
	TFT_CS_SetDigitalOutput;
	TFT_CS_SetHigh;
if (_hardwareSPI == false)
{
	TFT_SCLK_SetDigitalOutput;
	TFT_SDATA_SetDigitalOutput;
	TFT_SCLK_SetLow;
	TFT_SDATA_SetLow;
}else{
	TFTHWSPIInitialize();
}
	cmd89();
	AdjustWidthHeight();
	TFTsetRotation(TFT_Degrees_0);
}


/*!
	@brief 横竖屏切换（带偏移微调）
	@param rot  0=0度 1=顺时针90 2=180 3=270
	@param xoff 列偏移，yoff 行偏移
	@note  240x240 面板的显存是 240x320，旋转 90/270 时可见区要在长轴上重新对位，
		   否则只会画出一部分（"只有一半"）。偏移由上层微调后传进来。
*/
void ST7789_TFT ::TFTsetRotationEx(uint8_t rot, uint16_t xoff, uint16_t yoff) {
	// MY=0x80 MX=0x40 MV=0x20
	static const uint8_t madctl[4] = {
		0x00,                                  // 0   正常
		ST7789_MADCTL_MX | ST7789_MADCTL_MV,   // 90  顺时针
		ST7789_MADCTL_MX | ST7789_MADCTL_MY,   // 180
		ST7789_MADCTL_MY | ST7789_MADCTL_MV    // 270
	};

	rot &= 3;
	writeCommand(ST7789_MADCTL);
	writeData(madctl[rot]);

	if (rot == 1 || rot == 3) {
		// 旋转 90/270：宽高互换，窗口沿长轴平移
		_widthTFT  = _heightStartTFT;
		_heightTFT = _widthStartTFT;
		_XStart = xoff;
		_YStart = yoff;
	} else {
		_widthTFT  = _widthStartTFT;
		_heightTFT = _heightStartTFT;
		_XStart = xoff;
		_YStart = yoff;
	}
}

/*!
	@brief Toggle the invert mode
	@param invert true invert off , false invert on
*/
void ST7789_TFT ::TFTchangeInvertMode(bool invert) {
	if(invert) {
		writeCommand(ST7789_INVOFF);
	} else {
		writeCommand(ST7789_INVON);
	}
}

/*!
	@brief Toggle the partial display mode
	@param partialDisplay true  on false  off
*/
void ST7789_TFT ::TFTpartialDisplay(bool partialDisplay){
	if(partialDisplay) {
		writeCommand(ST7789_PTLON);
	} else {
		writeCommand(ST7789_NORON);
	}
}

/*!
	@brief enable /disable display mode
	@param enableDisplay true enable on false disable
*/
void ST7789_TFT ::TFTenableDisplay(bool enableDisplay){
	if(enableDisplay) {
		writeCommand(ST7789_DISPON);
	} else {
		writeCommand(ST7789_DISPOFF);
	}
}

/*!
	@brief Toggle the sleep mode
	@param sleepMode true sleep on false sleep off
*/
void ST7789_TFT ::TFTsleepDisplay(bool sleepMode){
	if(sleepMode) {
		writeCommand(ST7789_SLPIN);
		TFT_MILLISEC_DELAY(5);
	} else {
		writeCommand(ST7789_SLPOUT);
		TFT_MILLISEC_DELAY(120);
	}
}

/*!
	@brief Toggle the idle display mode
	@param idleMode true enable on false disable
*/
void ST7789_TFT ::TFTidleDisplay(bool idleMode){
	if( idleMode) {
		writeCommand(ST7789_IDLE_ON);
	} else {
		writeCommand(ST7789_IDLE_OFF);
	}
}

/*!
	@brief return Display to normal mode
	@note used after scroll set for example
*/
void ST7789_TFT::TFTNormalMode(void){writeCommand(ST7789_NORON);}


/*!
	@brief: change rotation of display.
	@param mode TFT_rotate_e enum
	0 = Normal
	1=  90 rotate
	2 = 180 rotate
	3 =  270 rotate
*/
void ST7789_TFT ::TFTsetRotation(TFT_rotate_e mode) {
	uint8_t madctl = 0;
	uint8_t rotation;
	rotation = mode % 4;
	switch (rotation) {
		case TFT_Degrees_0 :
			madctl = ST7789_MADCTL_MX | ST7789_MADCTL_MY | ST7789_MADCTL_RGB;
			_widthTFT =_widthStartTFT;
			_heightTFT = _heightStartTFT;
			_XStart = _colstart;
			_YStart = _rowstart;
			break;
		case TFT_Degrees_90:
			madctl = ST7789_MADCTL_MY | ST7789_MADCTL_MV | ST7789_MADCTL_RGB;
			_YStart = _colstart;
			_XStart = _rowstart;
			_widthTFT  =_heightStartTFT;
			_heightTFT = _widthStartTFT;
			break;
		case TFT_Degrees_180:
			madctl = ST7789_MADCTL_RGB;
			_XStart = _colstart;
			_YStart = _rowstart;
			_widthTFT =_widthStartTFT;
			_heightTFT = _heightStartTFT;
			break;
		case TFT_Degrees_270:
			madctl = ST7789_MADCTL_MX | ST7789_MADCTL_MV | ST7789_MADCTL_RGB;
			_YStart = _colstart;
			_XStart = _rowstart;
			_widthTFT =_heightStartTFT;
			_heightTFT = _widthStartTFT;
			break;
	}
	writeCommand(ST7789_MADCTL);
	writeData(madctl);
}

/*!
	@brief initialise the variables that define the size of the screen
	@param colOffset Column offset
	@param rowOffset row offset
	@param width_TFT width in pixels
	@param height_TFT height in pixels
	@note  The offsets can be adjusted for any issues with manufacture tolerance/defects
*/
void ST7789_TFT  :: TFTInitScreenSize(uint16_t colOffset, uint16_t rowOffset, uint16_t width_TFT, uint16_t height_TFT)
{
	_colstart = colOffset; 
	_rowstart = rowOffset;
	_XStart = colOffset; 
	_YStart = rowOffset;
	
	_widthTFT = width_TFT;
	_heightTFT = height_TFT;
	_widthStartTFT = width_TFT;
	_heightStartTFT = height_TFT;
}


/*!
	@brief intialise HW SPI setup
	@param speed_Khz SPI baudrate in Khz , 1000 = 1 Mhz
	@param spi_interface Spi interface, spi0 spi1 etc
	@note method overload used , method 1 hardware SPI 
*/
void ST7789_TFT  :: TFTInitSPIType(uint32_t speed_Khz,  spi_inst_t* spi_interface) 
{
	 _pspiInterface = spi_interface;
	_speedSPIKHz = speed_Khz;
	_hardwareSPI = true;
}

/*!
	@brief intialise SW SPI set
	@param CommDelay SW SPI GPIO delay
	@note method overload used , method 2 software SPI 
*/
void ST7789_TFT ::TFTInitSPIType(uint16_t CommDelay) 
{
	TFTSwSpiGpioDelaySet(CommDelay);
	_hardwareSPI = false;
}

/*!
	@brief Library version number getter
	@return The lib version number eg 171 = 1.7.1
*/
uint16_t ST7789_TFT::TFTLibVerNumGet(void) {return _LibVersionNum;}

/*!
	@brief Freq delay used in SW SPI getter, uS delay used in SW SPI method
	@return The  GPIO communications delay in uS
*/
uint16_t ST7789_TFT::TFTSwSpiGpioDelayGet(void){return _SWSPIGPIODelay;}

/*!
	@brief Freq delay used in SW SPI setter, uS delay used in SW SPI method
	@param CommDelay The GPIO communications delay in uS
*/
void  ST7789_TFT::TFTSwSpiGpioDelaySet(uint16_t CommDelay){_SWSPIGPIODelay = CommDelay;}


/*!
	@brief Command Initialization sequence for ST7789 display
*/
void ST7789_TFT::cmd89(void)
{
	uint8_t CASETsequence[] {0x00, 0x00, uint8_t(_widthStartTFT  >> 8),  uint8_t(_widthStartTFT  & 0xFF)};
	uint8_t RASETsequence[] {0x00, 0x00, uint8_t(_heightStartTFT >> 8) , uint8_t(_heightStartTFT & 0XFF)};
	
	writeCommand(ST7789_SWRESET);
	TFT_MILLISEC_DELAY (150);
	writeCommand(ST7789_SLPOUT);
	TFT_MILLISEC_DELAY (500);
	writeCommand(ST7789_COLMOD); //Set color mode
	writeData(0x55); // 16 bit color
	TFT_MILLISEC_DELAY (10);

	writeCommand(ST7789_MADCTL); // Mem access ctrl (directions)
	writeData(0x08); // Row/col address, top-bottom refresh

	writeCommand(ST7789_CASET);  //Column address set
	spiWriteDataBuffer(CASETsequence, sizeof(CASETsequence));
	writeCommand(ST7789_RASET);  //Row address set
	spiWriteDataBuffer(RASETsequence, sizeof(RASETsequence));

	writeCommand(ST7789_INVON);
	TFT_MILLISEC_DELAY (10);
	writeCommand(ST7789_NORON);
	TFT_MILLISEC_DELAY (10);
	writeCommand(ST7789_DISPON);
	TFT_MILLISEC_DELAY (10);
}

/*!
	@brief 中景园 1.54" 240x240 IPS (ST7789V) 厂商初始化序列
	@param horizontal 屏幕方向 : 0/1 = 竖屏 , 2/3 = 横屏 (与厂商例程 USE_HORIZONTAL 一致)
	@note  逐条移植自厂商 STM32 例程 HARDWARE/LCD/lcd_init.c 的 LCD_Init() / LCD_Address_Set()：
		   - MADCTL 不是 MX|MY ，而是厂商给的 0x00/0xC0/0x70/0xA0
		   - 240x240 面板的行偏移是 0 (不是 AdjustWidthHeight 里算出来的 80)
		   - 必须补上 B2/B7/BB/C2/C3/C4/C6/D0/E0/E1 这些电源与伽马寄存器
		   调用前先 TFTInitScreenSize(0, 0, 240, 240) + TFTSetupGPIO + TFTInitSPIType
*/
void ST7789_TFT::TFTST7789InitializeV154(uint8_t horizontal)
{
	// ---------- 0. 复位 ----------
	// 硬件复位脉冲（与厂商一致：低 100ms -> 高 100ms）
	TFT_RST_SetDigitalOutput;
	TFT_RST_SetHigh;
	TFT_MILLISEC_DELAY(100);
	TFT_RST_SetLow;
	TFT_MILLISEC_DELAY(100);
	TFT_RST_SetHigh;
	TFT_MILLISEC_DELAY(100);

	TFT_DC_SetDigitalOutput;
	TFT_DC_SetLow;
	TFT_CS_SetDigitalOutput;
	TFT_CS_SetHigh;

	// 【BUG 修复】原版这里无条件调用 TFTHWSPIInitialize()，
	// 于是只要 TFTInitSPIType(usDelay) 选了软件 SPI，初始化仍然会去配置硬件 SPI，
	// 结果 SCLK/SDATA 被交给 SPI 外设，位翻转那套 GPIO 输出彻底失效。
	// 这里改成和 TFTST7789Initialize() 一样，按 _hardwareSPI 分流。
	if (_hardwareSPI == false)
	{
		TFT_SCLK_SetDigitalOutput;
		TFT_SDATA_SetDigitalOutput;
		TFT_SCLK_SetLow;
		TFT_SDATA_SetLow;
	}
	else
	{
		TFTHWSPIInitialize();
	}

	// 初始化期间让 CS 全程保持低电平：
	// 每发一个字节就拉一次 CS，在高频下 CS 的高电平脉宽只有几十纳秒，
	// 有些面板/电平转换芯片识别不到这种窄脉冲，会把参数当命令丢掉。
	// 整段初始化只留一次片选边沿，最接近"一片 CS 包住整条命令+参数"的写法。
	TFTsetCSHold(true);

	// 兜底：再发一次软复位 0x01。
	// 如果 RES 那根线没接好（悬空），硬件复位脉冲其实没送到面板，
	// 这时软复位仍然能让控制器回到已知状态并正常工作；
	// 只有当 RES 被外部硬接成低电平时，任何命令才都不起作用（那只能查线）。
	writeCommand(0x01); // SWRESET
	TFT_MILLISEC_DELAY(150);

	// ---------- 1. 厂商初始化序列 ----------
	writeCommand(0x11); // Sleep out
	TFT_MILLISEC_DELAY(120);

	writeCommand(0x36); // MADCTL , 方向
	switch (horizontal)
	{
	case 0: writeData(0x00); break;
	case 1: writeData(0xC0); break;
	case 2: writeData(0x70); break;
	default: writeData(0xA0); break;
	}

	writeCommand(0x3A); // COLMOD : 16bit RGB565
	writeData(0x05);

	writeCommand(0xB2); // Porch setting
	writeData(0x0C); writeData(0x0C); writeData(0x00); writeData(0x33); writeData(0x33);

	writeCommand(0xB7); // Gate control
	writeData(0x35);

	writeCommand(0xBB); // VCOM = 1.35V
	writeData(0x32);

	writeCommand(0xC2); // VDV/VRH enable
	writeData(0x01);

	writeCommand(0xC3); // VRH = 4.8V
	writeData(0x15);

	writeCommand(0xC4); // VDV = 0V
	writeData(0x20);

	writeCommand(0xC6); // 60Hz
	writeData(0x0F);

	writeCommand(0xD0); // Power control
	writeData(0xA4); writeData(0xA1);

	writeCommand(0xE0); // 正伽马
	writeData(0xD0); writeData(0x08); writeData(0x0E); writeData(0x09); writeData(0x09);
	writeData(0x05); writeData(0x31); writeData(0x33); writeData(0x48); writeData(0x17);
	writeData(0x14); writeData(0x15); writeData(0x31); writeData(0x34);

	writeCommand(0xE1); // 负伽马
	writeData(0xD0); writeData(0x08); writeData(0x0E); writeData(0x09); writeData(0x09);
	writeData(0x15); writeData(0x31); writeData(0x33); writeData(0x48); writeData(0x17);
	writeData(0x14); writeData(0x15); writeData(0x31); writeData(0x34);

	writeCommand(ST7789_INVON); // 0x21
	writeCommand(ST7789_DISPON); // 0x29

	// ---------- 2. 窗口偏移 : 与厂商 LCD_Address_Set() 完全一致 ----------
	// 0/1(竖屏): 不加偏移 ; 2(横屏): 行 +80 ; 3(横屏): 列 +80
	uint16_t xoff = 0, yoff = 0;
	if (horizontal == 2)
		yoff = 80;
	else if (horizontal == 3)
		xoff = 80;

	_colstart = _colstart2 = xoff;
	_rowstart = _rowstart2 = yoff;
	_XStart = xoff;
	_YStart = yoff;
	// 不要走 AdjustWidthHeight() ：它给 240x240 算出的是行偏移 80 ，那是别的面板的映射
	_widthTFT = _widthStartTFT;
	_heightTFT = _heightStartTFT;

	// 清空整块显存。
	// ST7789 的 GRAM 上电后是随机值，只写"自己以为的 240x240 区域"会留下没碰过的
	// 白底/随机黑白线/紫色条纹。这里按 ST7789 的物理显存 240x320 全刷一遍，
	// 保证无论面板实际可见区在哪一段，屏幕都能干净。
	TFTFillGRAM(ST7789_BLACK);

	// 初始化结束，恢复"每个字节翻转 CS"的常规行为（Flash 共用 SPI，不能常拉低 CS）
	TFTsetCSHold(false);
}

/*!
	@brief 把 ST7789 的整块物理显存(240x320)刷成同一颜色
	@param color 565 16-bit 颜色
	@note 不走 _XStart/_YStart 偏移，窗口固定 0..239 / 0..319 ；
		  用于初始化时清除上电随机显存，不受 TFTInitScreenSize 的尺寸限制
*/
void ST7789_TFT::TFTFillGRAM(uint16_t color)
{
	uint8_t seqCASET[] {0x00, 0x00, 0x00, 0xEF}; // 列 0..239
	uint8_t seqRASET[] {0x00, 0x00, 0x01, 0x3F}; // 行 0..319

	uint8_t line[240 * 2];
	uint8_t hi = color >> 8;
	uint8_t lo = color & 0xFF;
	for (uint16_t i = 0; i < 240; i++)
	{
		line[2 * i] = hi;
		line[2 * i + 1] = lo;
	}

	writeCommand(ST7789_CASET);
	spiWriteDataBuffer(seqCASET, sizeof(seqCASET));
	writeCommand(ST7789_RASET);
	spiWriteDataBuffer(seqRASET, sizeof(seqRASET));
	writeCommand(ST7789_RAMWR);
	for (uint16_t y = 0; y < 320; y++)
	{
		spiWriteDataBuffer(line, sizeof(line));
	}
}

/*!
	@brief Initialization  width and height code common to all ST7789 displays
	@note ST7789 display require an offset calculation which differs for different size displays
*/
void ST7789_TFT::AdjustWidthHeight() {
	if (_widthTFT == 240 && _heightTFT == 240) {
	// 1.3", 1.54" displays (right justified)
		_rowstart = (320 - _heightTFT);
		_rowstart2 = 0;
		_colstart = _colstart2 = (240 - _widthTFT);
	} else if (_widthTFT == 135 && _heightTFT == 240) {
	// 1.14" display (centered, with odd size)
		_rowstart = _rowstart2 = (int)((320 - _heightTFT) / 2);
		_colstart = (int)((240 - _widthTFT + 1) / 2);
		_colstart2 = (int)((240 - _widthTFT) / 2);
	} else {
	// 1.47", 1.69, 1.9", 2.0" displays (centered)
		_rowstart = _rowstart2 = (int)((320 - _heightTFT) / 2);
		_colstart = _colstart2 = (int)((240 - _widthTFT) / 2);
	}
}

/*!
  @brief SPI displays set an address window rectangle for blitting pixels
  @param  x0 Top left corner x coordinate
  @param  y0  Top left corner y coordinate
  @param  x1  Width of window
  @param  y1  Height of window
  @note https://en.wikipedia.org/wiki/Bit_blit
 */
void ST7789_TFT::TFTsetAddrWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
	// 【关键 BUG 修复】偏移必须先加到坐标上，再拆分高低字节。
	// 原代码是 (x0 >> 8) + _XStart 和 (x0 & 0xFF) + _XStart —— 偏移被加了两遍，
	// 240x240 面板 _YStart = 80 时 y0=0 会变成 0x5050 = 20560，窗口落在不存在的显存行上，
	// 面板直接把数据丢掉 => 背光亮、屏幕全黑。
	uint16_t xs = x0 + _XStart;
	uint16_t xe = x1 + _XStart;
	uint16_t ys = y0 + _YStart;
	uint16_t ye = y1 + _YStart;
	uint8_t seqCASET[]    {uint8_t(xs >> 8), uint8_t(xs & 0xFF), uint8_t(xe >> 8), uint8_t(xe & 0xFF)};
	uint8_t seqRASET[]    {uint8_t(ys >> 8), uint8_t(ys & 0xFF), uint8_t(ye >> 8), uint8_t(ye & 0xFF)};
	writeCommand(ST7789_CASET); //Column address set
	spiWriteDataBuffer(seqCASET, sizeof(seqCASET));
	writeCommand(ST7789_RASET); //Row address set
	spiWriteDataBuffer(seqRASET, sizeof(seqRASET));
	writeCommand(ST7789_RAMWR); // Write to RAM*/
}

/*!
	@brief This method defines the Vertical Scrolling Area of the display where:
	@param top_fix_heightTFT describes the Top Fixed Area,
	@param bottom_fix_heightTFT describes the Bottom Fixed Area and
	@param _scroll_direction is scroll direction (0 for top to bottom and 1 for bottom to top).
*/
void ST7789_TFT::TFTsetScrollDefinition(uint16_t top_fix_heightTFT, uint16_t bottom_fix_heightTFT, bool _scroll_direction) {
	uint16_t scroll_heightTFT;
	scroll_heightTFT = 320- top_fix_heightTFT - bottom_fix_heightTFT; // ST7789 320x240 VRAM
	writeCommand(ST7789_VSCRDEF);
	writeData(top_fix_heightTFT >> 8);
	writeData(top_fix_heightTFT & 0xFF);
	writeData(scroll_heightTFT >> 8);
	writeData(scroll_heightTFT & 0xFF);
	writeData(bottom_fix_heightTFT >> 8);
	writeData(bottom_fix_heightTFT & 0xFF);
	//writeCommand(ST7789_MADCTL);

	if (_scroll_direction) {
		writeData(ST7789_SRLBTT); //bottom to top
	} else {
		writeData(ST7789_SRLTTB); //top to bottom
	}
}

/*!
	@brief This method is used together with the TFTsetScrollDefinition.
*/
void ST7789_TFT ::TFTVerticalScroll(uint16_t _vsp) {
	writeCommand(ST7789_VSCRSADD);
	writeData(_vsp >> 8);
	writeData(_vsp & 0xFF);
}

/*!
	@brief Software reset command
*/
void ST7789_TFT::TFTresetSWDisplay(void) 
{
  writeCommand(ST7789_SWRESET);
  TFT_MILLISEC_DELAY(5);
}


/*!
	@brief 配置背光(BLK)引脚 , 例如 TFTBacklightSetup(20) 对应 GP20
	@param gpio 背光控制 GPIO , 传 -1 表示不接背光控制(常亮)
	@param activeHigh true = 高电平点亮(默认) , false = 低电平点亮
	@note 调用后背光处于关闭状态 , 需要自己调用 TFTBacklight(true) 点亮
*/
void ST7789_TFT::TFTBacklightSetup(int8_t gpio, bool activeHigh)
{
	_TFT_BLK = gpio;
	_TFT_BLKActiveHigh = activeHigh;
	if (_TFT_BLK < 0)
		return;
	TFT_BLK_INIT;
	TFT_BLK_SetDigitalOutput;
	TFTBacklight(false);
}

/*!
	@brief 打开/关闭背光
	@param on true 点亮 , false 熄灭
	@note 未调用 TFTBacklightSetup 时本方法无效
*/
void ST7789_TFT::TFTBacklight(bool on)
{
	if (_TFT_BLK < 0)
		return;
	if (_TFT_BLKActiveHigh)
	{
		if (on) { TFT_BLK_SetHigh; } else { TFT_BLK_SetLow; }
	}
	else
	{
		if (on) { TFT_BLK_SetLow; } else { TFT_BLK_SetHigh; }
	}
}

/*
 * terminal.c
 *
 *  Created on: Sep 3, 2025
 *      Author: avramenko_ao
 */

#include	"dspa.h"
#include	"dspa_defs.h"
#include 	"dspa_sigdefs.h"

#include	"board_support_package.h"
#include 	"terminal.h"
#include	"std_com.h"
#include	"wrapper.h"
#include 	"version_control.h"
#include 	"w25q128.h"
#include 	"pin_mgmt.h"
#include 	"locker.h"
#include	"terminal_signals.h"

/*
 * 	main terminal uart
 */

Uart_ctrl_t	uctrl;

static	PROG_Config_t	PROG_Config;
static	SYS_Config_t  	SYS_Config;
static 	bool reset_request=	false;

static	void led_blink(bool fl_stay_here);

static 	bool fl_stay_here=		false;
static 	int	handle;

//	terminal communication functions
static int	Send(du8 *const pbuf, const unsigned int num);
static int	InBufUsed(void);
static int	GetData(du8 *const pbuf, const unsigned int num);
static void	FlushInBuffer(void);

//	main device functions
static dboolean	sys_SaveSettings(void);
static void	sys_Reset(void);
static char*	sys_SelfTest(void);

//	main	programming functions
static du32		prg_ReadId(const du8 dev_num);
static dboolean prg_Read(const du8 dev_num, du8 *const pusData,	const du32 ulStartAddress);
static dboolean prg_Erase(const du8 dev_num);
static dboolean prg_Write(const du8 dev_num, du8 *const pusData, const du32 ulStartAddress);
static void		prg_Reset(const du8 dev_num);
static dboolean prg_Finish(const du8 dev_num);


static	char* uint32_to_string(uint32_t n, char* buffer, size_t buffer_size) ;

Dev_descriptor_t dev_descr_arr[_ID_DEV_NUM] =
{

	{
	//	FLASH
		"DD4-W25Q128JV/M_ID=",
		W25Q128_PAGE_SIZE,
		W25Q128_PAGE_SIZE,
		//DSPA_CFG_READ_PAGE_SIZE,
		_TERMINAL_FPFA_MAX_NUM_BLOCK_*W25Q128_BLOCK_SIZE,
		W25Q128_TIMEOUT_CHIP_WRITE_S,
		W25Q128_TIMEOUT_CHIP_ERASE_S,
		dtrue,
		0,
		0
		}
};

/*
 *	Telemetry descriptor
 */
TEL_Descriptor_t TEL_dscr = {
		100/*us*/* (_TERMINAL_TASK_TICK_ * 1000),	// Period (lsb = 0.01 us)
		TEL_MAX_SIGNALS, 		// maximum number signals permitted to use in telemetry
		0,  									// Frame size (not supportes)
		TEL_ATTR_SUPPORT_BUFFER					//attributes
		};

/*
 * 	Initialization dspa  system
 */

bool terminal_init(void) {


	PROG_Config.descriptor = dev_descr_arr;
	PROG_Config.descriptor_size = 	_ID_DEV_NUM;

	PROG_Config.FuncPtr_ReadId =	&prg_ReadId;
	PROG_Config.FuncPtr_Read = 		&prg_Read;
	PROG_Config.FuncPtr_Erase = 	&prg_Erase;
	PROG_Config.FuncPtr_Write = 	&prg_Write;
	PROG_Config.FuncPtr_Reset = 	&prg_Reset;
	PROG_Config.Func_Ptr_Finish = 	&prg_Finish;



	SYS_Config.FuncPtr_SaveSettings=&sys_SaveSettings;
	SYS_Config.FuncPtr_SelfTest=	&sys_SelfTest;
	SYS_Config.FuncPtr_SysReset=	&sys_Reset;


	/*SYS_Config.system_info=	device_info_create();*/

	SYS_Config.system_info = device_info_create(LOCKER_PASSWORD);

	SYS_Init(&SYS_Config);

	PROG_Init(&PROG_Config);
	TEL_Set_descriptor(&TEL_dscr);
	dspa_dispatcher_init(Send, GetData, InBufUsed, FlushInBuffer);
	handle=	init_terminal_signals();


	/*	 uart initialization	*/
	if	(!STLINK_Is_Connected()){
		/* stm32 -> 221V34F26 connector */
		uctrl.huart=			&huart1;
		uctrl.dma_handle_rx=	&hdma_usart1_rx;
		uctrl.dma_handle_tx=	&hdma_usart1_tx;
	}else{
		uctrl.huart=			&huart6;
		uctrl.dma_handle_rx=	&hdma_usart6_rx;
		uctrl.dma_handle_tx=	&hdma_usart6_tx;
	}

	uctrl.rx_buf_size= 		_TERMINAL_RX_BUFF_SIZE_;
	uctrl.tx_buf_size= 		_TERMINAL_TX_BUFF_SIZE_;
	com_init(&uctrl);

#ifdef	_TERMINAL_PERMISSION_WRAPPER_
	wrp_init(&uctrl, _TERMINAL_WRAPPER_ADDRESS_, _TERMINAL_WRAPPER_ALT_ADDRESS_, _TERMINAL_RECEIVE_TIMEOUT_US_);
#endif

	com_start_receive(&uctrl);

	return	true;

}


/*
 *	Handling DSPAssist Task
 */
void terminal_task(void) {

	terminal_telemetry_handler();

	dspa_dispatcher(_TERMINAL_TASK_TICK_ * 1000);

#ifdef	_TERMINAL_PERMISSION_WRAPPER_
	com_check_timeout(&uctrl, _TERMINAL_TASK_TICK_ * 1000);
#endif

	osDelay(_TERMINAL_TASK_TICK_);

	led_blink(fl_stay_here);


	if (reset_request) {
		bsp_system_reset();
	}

}




void	terminal_telemetry_handler(void){
	TEL_Sample_Update(handle);			// Telemetry: update sample value
	TEL_Sample_Save();					// Telemetry: save sample to buffer
}


/**************************************************************************************************
 *  terminal communication functionS
 *************************************************************************************************/
//	Translate data -> UART
static int Send(unsigned char *const buf, const unsigned int num) {
	com_send(&uctrl, buf, num);
	fl_stay_here=	true;

	return num;
}

//	Copy ingoing dataS -> buffer 'buf'
static int GetData(unsigned char *const buf, const unsigned int num) {

	unsigned int num_i = num;
	if (num_i == 0){
		num_i = com_inbuf_used(&uctrl);
	}
	if (num_i == 0){
		return 0;
	}
	com_inbuf_fetch(&uctrl, buf, num_i);

	return num_i;
}



//	How many data item
static int InBufUsed(void){
	return com_inbuf_used(&uctrl);
}

//	Reset input buffers
static void FlushInBuffer(void){
	com_flush_in_buffer(&uctrl);
}

/**************************************************************************************************
 *	Main device functionS
 *	Maintaining the basic settings
 **************************************************************************************************/
static dboolean sys_SaveSettings(void){
	bool	result=	dtrue;
	return	result;
}

//	Device Reset
static void sys_Reset(void){
    reset_request = true;
}

//	Self test
static char* sys_SelfTest(void){
	static char result[64];
	char str[16];
	uint32_to_string(test_hardware_result, str, sizeof(str));
	snprintf(result, sizeof(result), "Self-diagnosis: Device status(0=ok): %s", str);
	return result;
}

/**************************************************************************************************
 *  main programming functions
 *************************************************************************************************/
//	read ID
static du32 prg_ReadId(const du8 dev_num) {
	uint32_t t=0;

	switch (dev_num) {
	case _ID_FPGA_FLASH:{
		t=	(uint32_t)DD2.manufacturer_id;
		break;
	}
	default:	break;
	}

	return t;
}


//	read page ( иногда ошибки *)
/*
static dboolean prg_Read(const du8 dev_num, du8 *const pusData,	const du32 ulStartAddress) {
	dboolean result = dfalse;

	switch (dev_num) {
	case _ID_FPGA_FLASH:{
		SPI_Bus_Acquire_For_STM32();
			result=	(W25Q128_ReadData(&DD2, ulStartAddress, pusData, W25Q128_PAGE_SIZE)==osOK);
		SPI_Bus_Release_To_FPGA();
		break;
	}
	default:	break;
	}
	return result;
}
*/

static dboolean prg_Read(const du8 dev_num, du8 *const pusData,	const du32 ulStartAddress) {
	dboolean result = dfalse;

	switch (dev_num) {
	case _ID_FPGA_FLASH:{
		SPI_Bus_Acquire_For_STM32();
		PIN_Reset(&pin_mr_prog);
		result=	(W25Q128_ReadData(&DD2, ulStartAddress, pusData, W25Q128_PAGE_SIZE)==osOK);
		break;
	}
	default:	break;
	}
	return result;
}



//	erase all memory
static dboolean prg_Erase(const du8 dev_num) {
	dboolean result=	false;

	switch (dev_num) {
	case _ID_FPGA_FLASH: {
		PIN_Reset(&pin_mr_prog);
		SPI_Bus_Acquire_For_STM32();
		for (uint32_t i = 0; i < _TERMINAL_FPFA_MAX_NUM_BLOCK_; i++) {
			if (W25Q128_BlockErase(&DD2, i * W25Q128_BLOCK_SIZE) != osOK) {
				SPI_Bus_Release_To_FPGA();
				return	dfalse;
			}
		}
		SPI_Bus_Release_To_FPGA();
		result=	dtrue;
		break;
	}
	default:	break;
	}
	return result;
}


//	write page
static dboolean prg_Write(const du8 dev_num, du8 *const pusData,	const du32 ulStartAddress) {
	dboolean result = dfalse;

	switch (dev_num) {
	case _ID_FPGA_FLASH: {
		if (!SPI_Bus_Is_Acquired()) {
			SPI_Bus_Acquire_For_STM32();
		}
		result =(W25Q128_PageProgram(&DD2, ulStartAddress, pusData, W25Q128_PAGE_SIZE) == osOK);
		break;
	}
	default:	break;
	}
	return result;
}

//	reset
static void prg_Reset(const du8 dev_num) {

	//jump_main_application(SELF_APPL_ADDRESS);
	SPI_Bus_Release_To_FPGA();
	FPGA_Reset_OS(10);
}



//	Finish programming
static dboolean prg_Finish(const du8 dev_num) {
	dboolean result = dfalse;
	switch (dev_num) {
	case _ID_FPGA_FLASH: {
		SPI_Bus_Release_To_FPGA();
		FPGA_Reset_OS(10);
		result=	true;
		break;
	}
	default:
		break;
	}

	return result;
}






//	Led blink
static	void led_blink(bool f) {

#define		_LED_PERIOD_	(1500*_TERMINAL_TASK_TICK_)

	static uint32_t tick_old = 0;

	uint32_t now = osKernelGetTickCount();	//xTaskGetTickCount();
	uint32_t delta = now - tick_old;
	uint32_t time_on =	(f) ? (_LED_PERIOD_ / 2) : (_LED_PERIOD_ / 30);

	if (delta < time_on) {
		PIN_Set(&pin_led_green);
	} else {
		PIN_Reset(&pin_led_green);
	}

	if (delta >= _LED_PERIOD_)
		tick_old = now;
}




static	char* uint32_to_string(uint32_t n, char* buffer, size_t buffer_size) {
    if (buffer_size < 11) return NULL; // Проверка размера буфера

    if (n == 0) {
        buffer[0] = '0';
        buffer[1] = '\0';
        return buffer;
    }

    char temp[11];
    int i = 0;

    while (n > 0) {
        temp[i++] = '0' + (n % 10);
        n /= 10;
    }

    // Разворачиваем строку
    int j = 0;
    while (i > 0) {
        buffer[j++] = temp[--i];
    }
    buffer[j] = '\0';

    return buffer;
}


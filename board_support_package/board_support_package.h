/*
 * board_support_package.h
 *
 *  Created on: Feb 1, 2026
 *      Author: aao19
 */

#ifndef BOARD_SUPPORT_PACKAGE_H_
#define BOARD_SUPPORT_PACKAGE_H_

#include	<math.h>
#include	<stdlib.h>
#include	<stdbool.h>
#include	<stddef.h>
#include 	<string.h>
#include 	<stdio.h>
#include 	<stdint.h>
#include 	"main.h"
#include 	"cmsis_os2.h"
#include 	"cmsis_os.h"
#include 	"limits.h"
#include 	"float.h"

#include	"usefull_define.h"

/* Comment if you don't need blocking. */
#define	_LOCK_CONTROL__ERMISSION_	1

/**********************************************************
 * 	STM32 hardware modules
 */
/*	SPI	*/
extern	SPI_HandleTypeDef	hspi1;	//	stm32 <-> fpga memory
/*	UART	*/
//	stm32 -> 221V34F26 connector
extern	UART_HandleTypeDef 	huart1;
extern	DMA_HandleTypeDef 	hdma_usart1_rx;
extern	DMA_HandleTypeDef 	hdma_usart1_tx;
//	stm32 -> ST-Link virtual com port
extern	UART_HandleTypeDef 	huart6;
extern	DMA_HandleTypeDef 	hdma_usart6_rx;
extern	DMA_HandleTypeDef 	hdma_usart6_tx;

// ADC
extern	ADC_HandleTypeDef hadc1;
// vt100 uart
extern UART_HandleTypeDef huart2;
extern DMA_HandleTypeDef hdma_usart2_rx;
extern DMA_HandleTypeDef hdma_usart2_tx;

/* ********************************************************
 * test	fault bits  */
#define		_B_TEST_HARDWARE_SUCCESS_	0
#define		_B_FAULT_OS_				B0
#define		_B_FAULT_PINS_				B1
#define		_B_FAULT_TERMINAL_			B2
#define 	_B_FAULT_CFG_				B3
#define		_B_FAULT_W25Q128_			B4
#define		_B_FAULT_LOCKER_			B5
#define		_B_FAULT_VT100_UART_		B6




/* vt100 test fsm */
typedef enum {
	__vt100_init_=0,
	__vt100_reset_,
	__vt100_work_
}t_vt100_fsm;





/*	global functions */
uint32_t 	init_hardware(void);
bool 		test_status_hardware(uint32_t module);
uint32_t 	get_status_hardware(void);
bool		get_rcc_csr(void);
void		bsp_system_reset(void);
float 		Read_Temperature(void);

void 		DWT_Init(void);
void 		DWT_DeInit(void);
void 		delay_us(const uint32_t us);

void 		vt100_fsm_task(void);

#endif /* BOARD_SUPPORT_PACKAGE_H_ */


#ifndef TERMINAL_SIGNALS_H_
#define TERMINAL_SIGNALS_H_

#include	"board_support_package.h"
#include 	"w25q128.h"
#include 	"locker.h"

#define		DSPA_SIGNALS_NAME		dspa


//	test hardware
extern	uint32_t	test_hardware_result;
extern	uint64_t	test_cnt;
extern	bool	 	clone_tp1;

// flash w25q128
extern	W25Q128_Handle_t 	DD2;

//	ADC
extern	float adc_voltage;
extern	float	cpu_temperature;

// terminal signals
extern	bool fl_vt100_test;
extern	char	symbol;
extern	bool	bold;

int	init_terminal_signals(void);

#endif /* TERMINAL_SIGNALS_H_ */

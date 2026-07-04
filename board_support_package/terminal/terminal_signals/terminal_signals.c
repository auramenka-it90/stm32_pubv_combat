/*
 * terminal_signals.c
 *
 *  Created on: Oct 6, 2020
 *      Author: Auramenka Andrew
 */

#include	"dspa.h"
#include	"dspa_defs.h"
#include 	"dspa_sigdefs.h"

#include	"terminal_signals.h"


#include	"vt100_esc.h"

static	char *sDEV = "";
static	char *sFLASH = "";
static	char *sVT_100 = "";
static	char *sLOCK = "";



uint32_t temp_password=	0xFFFFFFFF;
bool	fl_vt100_test=	false;
char	symbol= 1;
bool	bold=false;

SIGNALS_BEGIN(DSPA_SIGNALS_NAME)
	_STRING_R_  ("Operator interface board", sDEV, NULL),
		_U32_R_	("Test hardware",	test_hardware_result,&sDEV),
		_STRING_R_("W25Q128JVS", sFLASH, &sDEV),
			_BYTE_R_("JDECID0", DD2.manufacturer_id,&sFLASH),
			_BYTE_R_("JDECID1", DD2.memory_type,&sFLASH),
			_BYTE_R_("JDECID2", DD2.capacity_id,&sFLASH),
			_U64_R_("DD2 UID", 	DD2.unique_id,&sFLASH),
		_STRING_R_("VT100", sVT_100, &sDEV),
			_BOOL_RW_("local test vt100",fl_vt100_test, &sVT_100),
			_BYTE_RW_("vt100 symbol", symbol, &sVT_100),
			_BOOL_RW_("bold font", bold, &sVT_100),
		_STRING_R_("debugging", sLOCK, &sDEV),
			_BYTE_RW_("test counter ", test_cnt,&sLOCK),
			_FLOAT_R_("adc voltage(v)", adc_voltage, &sLOCK),
			_FLOAT_R_("cpu  temperature(°C)", cpu_temperature, &sLOCK),
			_U32_RW_("magic",	temp_password, &sLOCK),
			_U32_RW_("current counter",LOCKER_COUNTER, &sLOCK),
			_U32_RW_("threshold",LOCKER_THRESHOLD, &sLOCK)

SIGNALS_END(DSPA_SIGNALS_NAME)





int	init_terminal_signals(void){
	return	SIG_INIT(DSPA_SIGNALS_NAME);
}



/*
 * 	Reaction to changes in FPGA control signals (eAssist)
 */

extern t_vt100_fsm	vt100_fsm;

void signal_change_handler(void *s) {
	if (s == &temp_password) {
		if (Locker_SaveDataWithPassword(temp_password)==osOK){
			temp_password=0xFFFFFFFF;
		}
	}

	if (s==&bold){
		if (bold){
			_vt100_bold_on_
		}else{
			_vt100_bold_off_
		}
	}

}

/*
 * Copyright (c) 2017, Arm Limited and affiliates.
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "BYZANCE_UBLOX_PPP_CellularPower.h"

#include "onboard_modem_api.h"

using namespace mbed;

BYZANCE_UBLOX_PPP_CellularPower::BYZANCE_UBLOX_PPP_CellularPower(ATHandler &atHandler) : AT_CellularPower(atHandler), _rst(X01,PIN_OUTPUT,OpenDrain,0)
{

}

BYZANCE_UBLOX_PPP_CellularPower::~BYZANCE_UBLOX_PPP_CellularPower()
{

}

nsapi_error_t BYZANCE_UBLOX_PPP_CellularPower::on()
{
	_rst = 0;
	Thread::wait(50);
	UARTSerial *pointer = (UARTSerial *)_at.get_file_handle();
	pointer->set_baud(115200);
	_rst = 1;
	//Thread::wait(100);
#if MODEM_ON_BOARD
    ::onboard_modem_init();
    ::onboard_modem_power_up();
#endif
    return NSAPI_ERROR_OK;
}

nsapi_error_t BYZANCE_UBLOX_PPP_CellularPower::off()
{
	_rst = 0;
#if MODEM_ON_BOARD
    ::onboard_modem_power_down();
#endif
    return NSAPI_ERROR_OK;
}

nsapi_error_t BYZANCE_UBLOX_PPP_CellularPower::set_at_mode()
{
	printf("set at mode called\n");
	char buf[64];
	memset(buf,0,sizeof(buf));
    _at.lock();
    _at.flush();
    _at.cmd_start("AT&K0"); //setup modem not to use hardware handshaking
    _at.cmd_stop();
    _at.resp_start();
    _at.resp_stop();

    _at.cmd_start("ATE0"); // echo off
    _at.cmd_stop();
    _at.resp_start();

    _at.resp_stop();

    _at.cmd_start("AT+CMEE=1"); // verbose responses
    _at.cmd_stop();
    _at.resp_start();
    _at.resp_stop();

    _at.cmd_start("AT+UGPIOC=16,2"); // Set GPIO 16 (Network LED) to network mode
    _at.cmd_stop();
    _at.resp_start("OK");
    printf("UGPIOC info resp %d\n",_at.info_resp());
    _at.resp_stop();

    _at.cmd_start("AT+CGMM"); // get version
	_at.cmd_stop();
	_at.resp_start("SARA-U2");
	bool setup_higher_baudrate = _at.info_resp();
	_at.resp_stop();
	if(setup_higher_baudrate){		//for SARA-U2
	    _at.cmd_start("AT+IPR=460800"); // setup higher baudrate on modem
	    _at.cmd_stop();
	    _at.resp_start();
	    _at.resp_stop();
	    // setup on our serial
	    UARTSerial *pointer = (UARTSerial *)_at.get_file_handle();
	    pointer->set_baud(460800);
	    wait_ms(10);
	}

    return _at.unlock_return_error();
}

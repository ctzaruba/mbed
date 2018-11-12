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

#include "BYZANCE_UBLOX_PPP_CellularSIM.h"

#include "AT_CellularSIM.h"
#include "CellularLog.h"

using namespace mbed;


char*				BYZANCE_UBLOX_PPP_CellularSIM::_imsi;
char*				BYZANCE_UBLOX_PPP_CellularSIM::_iccid;

BYZANCE_UBLOX_PPP_CellularSIM::BYZANCE_UBLOX_PPP_CellularSIM(ATHandler &atHandler) : AT_CellularSIM(atHandler)
{
}

BYZANCE_UBLOX_PPP_CellularSIM::~BYZANCE_UBLOX_PPP_CellularSIM()
{
}

char* BYZANCE_UBLOX_PPP_CellularSIM::get_imsi_str(){
		return _imsi;
}

char* BYZANCE_UBLOX_PPP_CellularSIM::get_iccid_str(){
		return _iccid;
}

nsapi_error_t BYZANCE_UBLOX_PPP_CellularSIM::get_imsi(char *imsi)
{
    if (imsi == NULL) {
        return NSAPI_ERROR_PARAMETER;
    }


    /*

		Next section is Byzance Hack to gather IMSI and iCCID  Code from SIM card during the init process 
		when is GPRS/LTE modul in the command mode. This issue is linked with HW-1290


		This function os called when the GPRS/LTE modul is being connected and the connect() method is called from EasyCellularConnection
    */

        
    int len = 0;
    int cnt = 0;

    // Ublox sometimes dont respond for command when the SIM card is accessed, thus its tried until its done correctely. 
    while(_imsi == NULL && cnt < 6){

        // Mutex 
        _at.lock();
        // Send AT command to Ublox
        _at.cmd_start("AT+CIMI");
        _at.cmd_stop();
        _at.resp_start();
        len = _at.read_string(imsi, MAX_IMSI_LENGTH);


        if (len > 0) {


            imsi[15] = '\0';
        
            if(_imsi == NULL){
                _imsi = (char*) malloc((16)*sizeof(char));
            }

            // IMSI has usually 15 numbers 
            memcpy(_imsi, imsi, 16);

        }

        _at.resp_stop();
        _at.unlock();

        cnt++;

    }


     // Create buffer for ICCID, which usually has 18 digits + ending char \0
    int buf_size = 19+1;
    char buf[buf_size];

    // SEND AT command to UBlox
    _at.lock();
    _at.cmd_start("AT+CCID");
    _at.cmd_stop();
    _at.resp_start("+CCID:");
    // recieve data
    len = _at.read_string(buf, buf_size);
    

    // Copy string to class private variable _iccid
    if(len > 0){

        buf[buf_size-1] = '\0';
        if(_iccid == NULL){
            _iccid = (char*) malloc((buf_size)*sizeof(char));
        }

        memcpy(_iccid, buf, buf_size);

    }

    _at.resp_stop();

    return _at.unlock_return_error();

    /* END OF BYZANCE HACK*/
    
}


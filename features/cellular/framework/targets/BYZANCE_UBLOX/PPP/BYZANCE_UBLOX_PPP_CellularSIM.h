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

#ifndef BYZANCE_UBLOX_PPP_CELLULAR_SIM_H_
#define BYZANCE_UBLOX_PPP_CELLULAR_SIM_H_

#include "AT_CellularSIM.h"
#include "CellularSIM.h"
#include "AT_CellularBase.h"
#include "mbed.h"

namespace mbed {

class BYZANCE_UBLOX_PPP_CellularSIM : public AT_CellularSIM {
public:
    BYZANCE_UBLOX_PPP_CellularSIM(ATHandler &atHandler);
    virtual ~BYZANCE_UBLOX_PPP_CellularSIM();

    /**
    Public static getter foo IMSI code 
    */
    static char* get_imsi_str();


    /**
    Public static getter foo ICCID code 
    */
    static char* get_iccid_str();


    virtual nsapi_error_t get_imsi(char *imsi);


protected:

	static char* _imsi;
	static char* _iccid;
  


};

MBED_DEPRECATED_SINCE("mbed-os-5.9", "This API will be deprecated, Use BYZANCE_UBLOX_PPP_CellularSIM instead of BYZANCE_UBLOX_LISA_U_CellularSIM.")
class BYZANCE_UBLOX_LISA_U_CellularSIM : public BYZANCE_UBLOX_PPP_CellularSIM {
};

} // namespace mbed

#endif // BYZANCE_UBLOX_PPP_CELLULARSIM_H_

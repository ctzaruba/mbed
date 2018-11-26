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

#ifndef BYZANCE_UBLOX_PPP_H_
#define BYZANCE_UBLOX_PPP_H_

#include "AT_CellularDevice.h"

namespace mbed {

class BYZANCE_UBLOX_PPP : public AT_CellularDevice {

public:
    BYZANCE_UBLOX_PPP(events::EventQueue &queue);
    virtual ~BYZANCE_UBLOX_PPP();

public: // CellularDevice
    virtual CellularNetwork *open_network(FileHandle *fh);
    virtual CellularPower *open_power(FileHandle *fh);
    virtual CellularSIM *open_sim(FileHandle *fh);
};

MBED_DEPRECATED_SINCE("mbed-os-5.9", "This API will be deprecated, Use BYZANCE_UBLOX_PPP instead of BYZANCE_UBLOX_LISA_U.")
class BYZANCE_UBLOX_LISA_U : public BYZANCE_UBLOX_PPP {
};

} // namespace mbed

#endif // BYZANCE_UBLOX_PPP_H_

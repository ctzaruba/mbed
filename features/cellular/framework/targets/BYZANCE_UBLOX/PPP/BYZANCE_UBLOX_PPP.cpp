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

#include "BYZANCE_UBLOX_PPP.h"
#include "BYZANCE_UBLOX_PPP_CellularNetwork.h"
#include "BYZANCE_UBLOX_PPP_CellularPower.h"
#include "BYZANCE_UBLOX_PPP_CellularSIM.h"

using namespace mbed;
using namespace events;

BYZANCE_UBLOX_PPP::BYZANCE_UBLOX_PPP(EventQueue &queue) : AT_CellularDevice(queue)
{
}

BYZANCE_UBLOX_PPP::~BYZANCE_UBLOX_PPP()
{
}

CellularNetwork *BYZANCE_UBLOX_PPP::open_network(FileHandle *fh)
{
    if (!_network) {
        ATHandler *atHandler = get_at_handler(fh);
        if (atHandler) {
            _network = new BYZANCE_UBLOX_PPP_CellularNetwork(*atHandler);
            if (!_network) {
                release_at_handler(atHandler);
            }
        }
    }
    return _network;
}

CellularPower *BYZANCE_UBLOX_PPP::open_power(FileHandle *fh)
{
    if (!_power) {
        ATHandler *atHandler = get_at_handler(fh);
        if (atHandler) {
            _power = new BYZANCE_UBLOX_PPP_CellularPower(*get_at_handler(fh));
            if (!_power) {
                release_at_handler(atHandler);
            }
        }
    }
    return _power;
}

CellularSIM *BYZANCE_UBLOX_PPP::open_sim(FileHandle *fh)
{
    if (!_sim) {
        ATHandler *atHandler = get_at_handler(fh);
        if (atHandler) {
            _sim = new BYZANCE_UBLOX_PPP_CellularSIM(*atHandler);
            if (!_sim) {
                release_at_handler(atHandler);
            }
        }
    }
    return _sim;
}

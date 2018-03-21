#include "LoWPANNDInterface.h"
#include "include/nd_tasklet.h"
#include "callback_handler.h"
#include "mesh_system.h"
#include "randLIB.h"

#include "ns_trace.h"
#define TRACE_GROUP "nslp"

/*
 * this function initiazes interface and connects to mesh network
 * it returns NSAPI_ERROR_DEVICE_ERROR in case of hardware problem
 */

nsapi_error_t LoWPANNDInterface::initialize(NanostackRfPhy *phy)
{

	nsapi_error_t rc= MeshInterfaceNanostack::initialize(phy);
    nanostack_lock();
   if (register_phy() < 0) {
	   nanostack_unlock();
	   //printf("NSAPI_ERROR_DEVICE_ERROR\n");
	   return NSAPI_ERROR_DEVICE_ERROR;
   }

   // After the RF is up, we can seed the random from it.
   randLIB_seed_random();

   mesh_error_t status = init();
   if (status != MESH_ERROR_NONE) {
	   //printf("MESH_ERROR_NONE\n");
	   nanostack_unlock();
	   return map_mesh_error(status);
   }



   // Release mutex before blocking
   nanostack_unlock();
   return rc;
}

/*
 * this function does not really connect to the mesh
 * it just waits on the semafor for predefined time or
 * till it is released
 * in case of timeout, it returns error
 * in case of internal release it returns 0
 */

int LoWPANNDInterface::connect()
{
	static bool connect_called = 0;
	if(!connect_called){
		nanostack_lock();
		mesh_connect();
		nanostack_unlock();
		connect_called = 1;
	}
	//printf("connect called\n");
    int32_t count = connect_semaphore.wait(500);
    //printf("sem released called\n");
    if (count <= 0) {
        return NSAPI_ERROR_NO_CONNECTION; // sort of...
    }
    if(conn_stat == MESH_CONNECTED){
    	return 0;
    }
    return NSAPI_ERROR_NO_CONNECTION;

}

int LoWPANNDInterface::disconnect()
{
    nanostack_lock();

    mesh_error_t status = mesh_disconnect();

    nanostack_unlock();

    return map_mesh_error(status);
}

mesh_error_t LoWPANNDInterface::init()
{
    nd_tasklet_init();
    __mesh_handler_set_callback(this);
    _network_interface_id = nd_tasklet_network_init(_device_id);

    if (_network_interface_id == -2) {
        return MESH_ERROR_PARAM;
    } else if (_network_interface_id == -3) {
        return MESH_ERROR_MEMORY;
    } else if (_network_interface_id < 0) {
        return MESH_ERROR_UNKNOWN;
    }
    return MESH_ERROR_NONE;
}

mesh_error_t LoWPANNDInterface::mesh_connect()
{
    int8_t status = -9; // init to unknown error
    tr_debug("connect()");

    status = nd_tasklet_connect(&__mesh_handler_c_callback, _network_interface_id);

    if (status >= 0) {
        return MESH_ERROR_NONE;
    } else if (status == -1) {
        return MESH_ERROR_PARAM;
    } else if (status == -2) {
        return MESH_ERROR_MEMORY;
    } else if (status == -3) {
        return MESH_ERROR_STATE;
    } else {
        return MESH_ERROR_UNKNOWN;
    }
}

mesh_error_t LoWPANNDInterface::mesh_disconnect()
{
    int8_t status = -1;

    status = nd_tasklet_disconnect(true);

    if (status >= 0) {
        return MESH_ERROR_NONE;
    }

    return MESH_ERROR_UNKNOWN;
}

bool LoWPANNDInterface::getOwnIpAddress(char *address, int8_t len)
{
    tr_debug("getOwnIpAddress()");
    if (nd_tasklet_get_ip_address(address, len) == 0) {
        return true;
    }
    return false;
}

bool LoWPANNDInterface::getRouterIpAddress(char *address, int8_t len)
{
    tr_debug("getRouterIpAddress()");
    if (nd_tasklet_get_router_ip_address(address, len) == 0) {
        return true;
    }
    return false;
}

void LoWPANNDInterface::set_credentials(char *name, char key[16]){
	nd_tasklet_set_credentials(name, key);
}

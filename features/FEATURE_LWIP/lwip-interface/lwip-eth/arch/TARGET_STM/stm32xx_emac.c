#include "lwip/opt.h"

#include "netif/etharp.h"
#include "lwip/tcpip.h"
#include "lwip/ethip6.h"
#include <string.h>
#include "cmsis_os2.h"
#include "mbed_interface.h"

#include "arm_hal_phy.h"
#include "eth_arch.h"
#include "nat64_dri.h"

// Check for LWIP having Ethernet enabled
#if LWIP_ARP || LWIP_ETHERNET

// Check for Ethernet HAL being present
#ifdef ETH_SUCCESS

#define EMAC_DEBUG_ENABLED 0

#if EMAC_DEBUG_ENABLED
		#define EMAC_DEBUG(...);			printf(__VA_ARGS__);
#else
		#define EMAC_DEBUG(...);			{}
#endif

#define ENET_HDR_LEN                  (14)
//#define BYZANCE_USE_ETH_HEAP

#define USE_PHY_LAN8742 1

//#define USE_PHY_DP8384 1

#if defined(USE_NAT64)
struct netif *my_netif;
static phy_device_driver_s eth_device_driver;
static int8_t eth_interface_id = -1;
static void (*driver_readiness_status_callback)(uint8_t, int8_t) = 0;

#endif /* USE_NAT64 */

#define RECV_TASK_PRI           (osPriorityHigh)
#define PHY_TASK_PRI            (osPriorityLow)
#define PHY_TASK_WAIT           (200)

#if !defined(USE_PHY_DP83848) && !defined(USE_PHY_LAN8742)
    #define USE_PHY_DP83848 (1)
#endif

#if defined(USE_PHY_LAN8742)
    #define ETH_ARCH_PHY_ADDRESS    (0x00)
#elif defined(USE_PHY_DP8384)
    #define ETH_ARCH_PHY_ADDRESS    (0x01)
#else
    #define ETH_ARCH_PHY_ADDRESS    (0x00)
#endif

#if defined(USE_PHY_DP83848) && defined(USE_PHY_LAN8742)
    #error Use only one of USE_PHY_DP83848 or USE_PHY_LAN8742
#endif

// this is defined in stm32f4xx_hal_eth.c too
#ifndef ETH_TIMEOUT_AUTONEGO_COMPLETED
#define ETH_TIMEOUT_AUTONEGO_COMPLETED    ((uint32_t)5000U)
#endif

ETH_HandleTypeDef EthHandle;

#if defined(BYZANCE_USE_ETH_HEAP)
//allocate pointers in .bss 
ETH_DMADescTypeDef* DMARxDscrTab;
ETH_DMADescTypeDef* DMATxDscrTab;
uint8_t** Rx_Buff;
uint8_t** Tx_Buff;
#else
#if defined (__ICCARM__)   /*!< IAR Compiler */
  #pragma data_alignment=4
#endif
__ALIGN_BEGIN ETH_DMADescTypeDef DMARxDscrTab[ETH_RXBUFNB] __ALIGN_END; /* Ethernet Rx DMA Descriptor */

#if defined (__ICCARM__)   /*!< IAR Compiler */
  #pragma data_alignment=4
#endif
__ALIGN_BEGIN ETH_DMADescTypeDef DMATxDscrTab[ETH_TXBUFNB] __ALIGN_END; /* Ethernet Tx DMA Descriptor */

#if defined (__ICCARM__)   /*!< IAR Compiler */
  #pragma data_alignment=4
#endif
__ALIGN_BEGIN uint8_t Rx_Buff[ETH_RXBUFNB][ETH_RX_BUF_SIZE] __ALIGN_END; /* Ethernet Receive Buffer */

#if defined (__ICCARM__)   /*!< IAR Compiler */
  #pragma data_alignment=4
#endif
__ALIGN_BEGIN uint8_t Tx_Buff[ETH_TXBUFNB][ETH_TX_BUF_SIZE] __ALIGN_END; /* Ethernet Transmit Buffer */
#endif

static sys_sem_t rx_ready_sem;    /* receive ready semaphore */
static sys_mutex_t tx_lock_mutex;

// by Byzance
static bool _autonego_enabled();
static bool _perform_autonego();
static bool _link_up();

/* function */
static void _eth_arch_rx_task(void *arg);
static void _eth_arch_phy_task(void *arg);

#if LWIP_IPV4
static err_t _eth_arch_netif_output_ipv4(struct netif *netif, struct pbuf *q, const ip4_addr_t *ipaddr);
#endif
#if LWIP_IPV6
static err_t _eth_arch_netif_output_ipv6(struct netif *netif, struct pbuf *q, const ip6_addr_t *ipaddr);
#endif

static err_t _eth_arch_low_level_output(struct netif *netif, struct pbuf *p);
static struct pbuf * _eth_arch_low_level_input(struct netif *netif);
__weak uint8_t mbed_otp_mac_address(char *mac);
void mbed_default_mac_address(char *mac);

/**
 * Ethernet Rx Transfer completed callback
 *
 * @param  heth: ETH handle
 * @retval None
 */
void HAL_ETH_RxCpltCallback(ETH_HandleTypeDef *heth)
{
    sys_sem_signal(&rx_ready_sem);
}


/**
 * Ethernet IRQ Handler
 *
 * @param  None
 * @retval None
 */
void ETH_IRQHandler(void)
{
    HAL_ETH_IRQHandler(&EthHandle);
}



/**
 * In this function, the hardware should be initialized.
 * Called from eth_arch_enetif_init().
 *
 * @param netif the already initialized lwip network interface structure
 *        for this ethernetif
 */
static void _eth_arch_low_level_init(struct netif *netif)
{
    my_netif=netif;

    /* Init ETH */
    uint8_t MACAddr[6];
    EthHandle.Instance = ETH;
    /*
     * If autonego is enabled and init function passes without connected cable
     * autonego is never enabled. So it's not reliable.
     * Plus constructor is blocking and waits few seconds for cable to connect,
     * which is not appropriate.
     *
     * Its better to disable autonego in init and keep speed on 10M.
     *
     * Autonego can be enabled later and speed can be increased.
     */
    EthHandle.Init.AutoNegotiation = ETH_AUTONEGOTIATION_DISABLE;
    EthHandle.Init.Speed = ETH_SPEED_10M;
    EthHandle.Init.DuplexMode = ETH_MODE_FULLDUPLEX;
    EthHandle.Init.PhyAddress = ETH_ARCH_PHY_ADDRESS;
#if (MBED_MAC_ADDRESS_SUM != MBED_MAC_ADDR_INTERFACE)
    MACAddr[0] = MBED_MAC_ADDR_0;
    MACAddr[1] = MBED_MAC_ADDR_1;
    MACAddr[2] = MBED_MAC_ADDR_2;
    MACAddr[3] = MBED_MAC_ADDR_3;
    MACAddr[4] = MBED_MAC_ADDR_4;
    MACAddr[5] = MBED_MAC_ADDR_5;
#else
    mbed_mac_address((char *)MACAddr);
#endif
    EthHandle.Init.MACAddr = &MACAddr[0];
    EthHandle.Init.RxMode = ETH_RXINTERRUPT_MODE;
    EthHandle.Init.ChecksumMode = ETH_CHECKSUM_BY_HARDWARE;
    EthHandle.Init.MediaInterface = ETH_MEDIA_INTERFACE_RMII;
    HAL_StatusTypeDef rc;

    rc = HAL_ETH_Init(&EthHandle);

    switch(rc){
    case HAL_OK:
    	EMAC_DEBUG("===== init status = OK\n");
    	break;
    case HAL_ERROR:
    	EMAC_DEBUG("===== init status = ERROR\n");
    	break;
    case HAL_BUSY:
    	EMAC_DEBUG("===== init status = BUSY\n");
    	break;
    case HAL_TIMEOUT:
    	EMAC_DEBUG("===== init status = TIMEOUT\n");
    	break;
    default:
    	EMAC_DEBUG("===== init status = ?????\n");
    }

    /* Initialize Tx Descriptors list: Chain Mode */
    #if defined(BYZANCE_USE_ETH_HEAP)
    uint8_t* tempTX;
    Tx_Buff = malloc(ETH_TXBUFNB * sizeof(uint8_t*));
    tempTX = malloc(ETH_TXBUFNB * ETH_TX_BUF_SIZE);
    if(tempTX ==0 || Tx_Buff==0){
        EMAC_DEBUG("error allocate TX buf - is .bss in CCM?\n");
        return;
    }
    for (int i = 0; i < ETH_TXBUFNB; i++) {
      Tx_Buff[i] = tempTX + (i * ETH_TX_BUF_SIZE);
    }
    DMATxDscrTab=(ETH_DMADescTypeDef *)malloc(ETH_TXBUFNB*sizeof(ETH_DMADescTypeDef));
    if(DMATxDscrTab==0){
        EMAC_DEBUG("TX DMA malloc failed - is .bss in CCM?\n");
        return;
    }
    #endif

    HAL_ETH_DMATxDescListInit(&EthHandle, DMATxDscrTab, &Tx_Buff[0][0], ETH_TXBUFNB);

    /* Initialize Rx Descriptors list: Chain Mode  */
    #if defined(BYZANCE_USE_ETH_HEAP)
    uint8_t* tempRX;
    Rx_Buff = malloc(ETH_RXBUFNB * sizeof(uint8_t*));   //malloc pointers to buffers
    tempRX = malloc(ETH_RXBUFNB * ETH_RX_BUF_SIZE);     //malloc buffers
    if(tempRX == 0 || Rx_Buff==0){     //check buffers
        EMAC_DEBUG("error allocate RX buf - is .bss in CCM?\n");
        return;
    }
    //fill pointers
    for (int i = 0; i < ETH_RXBUFNB; i++) {
      Rx_Buff[i] = tempRX + (i * ETH_RX_BUF_SIZE);
    }
    //malloc DMA description table
    DMARxDscrTab=(ETH_DMADescTypeDef *)malloc(ETH_RXBUFNB*sizeof(ETH_DMADescTypeDef));
    if(DMARxDscrTab==0){     //check it
        EMAC_DEBUG("RX DMA malloc failed - is .bss in CCM?\n");
        return;
    }
    #endif
    HAL_ETH_DMARxDescListInit(&EthHandle, DMARxDscrTab, &Rx_Buff[0][0], ETH_RXBUFNB);

 #if LWIP_ARP || LWIP_ETHERNET
    /* set MAC hardware address length */
    netif->hwaddr_len = ETH_HWADDR_LEN;

    /* set MAC hardware address */
    netif->hwaddr[0] = EthHandle.Init.MACAddr[0];
    netif->hwaddr[1] = EthHandle.Init.MACAddr[1];
    netif->hwaddr[2] = EthHandle.Init.MACAddr[2];
    netif->hwaddr[3] = EthHandle.Init.MACAddr[3];
    netif->hwaddr[4] = EthHandle.Init.MACAddr[4];
    netif->hwaddr[5] = EthHandle.Init.MACAddr[5];

    /* maximum transfer unit */
    netif->mtu = 1500;

    /* device capabilities */
    /* don't set NETIF_FLAG_ETHARP if this device is not an ethernet one */
    netif->flags |= NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;
    
    /* Configure MAC */
    _eth_config_mac(&EthHandle);

    /* Enable MAC and DMA transmission and reception */
    HAL_ETH_Start(&EthHandle);
    
    /**** Configure PHY to generate an interrupt when Eth Link state changes ****/
    /* Read Register Configuration */
#if defined(USE_PHY_DP83848)
    HAL_ETH_ReadPHYRegister(&EthHandle, PHY_MICR, &regvalue);

    regvalue |= (PHY_MICR_INT_EN | PHY_MICR_INT_OE);

    /* Enable Interrupts */
    HAL_ETH_WritePHYRegister(&EthHandle, PHY_MICR, regvalue);

    /* Read Register Configuration */
    HAL_ETH_ReadPHYRegister(&EthHandle, PHY_MISR, &regvalue);

    regvalue |= PHY_MISR_LINK_INT_EN;

    /* Enable Interrupt on change of link status */
    HAL_ETH_WritePHYRegister(&EthHandle, PHY_MISR, regvalue);
#endif // defined(USE_PHY_DP83848)

#if defined(USE_PHY_LAN8742)
    /* Read Configuration and Enable Interrupts */

    /*
    NOTE:
    Its not necessary to enable interrupts in PHY_IMR register here,
    if you don't need LINK_DOWN interrupt.

    PROBLEM:
    LINK_DOWN interrupt is generated during LINK_DOWN event (obviously),
    but if you need to check if LINK is UP again (cable is reconnected),
    LINK_DOWN interrupt is of course not generated so it's useles in this case.

    SOLUTION:
    LINK status is better to detemine from BSR bit PHY_LINKED_STATUS
    */

    /*
    HAL_ETH_ReadPHYRegister(&EthHandle, PHY_IMR, &regvalue);
    regvalue |= (PHY_IMR_AN_COMPLETE | PHY_IMR_LINK_DOWN);
    HAL_ETH_WritePHYRegister(&EthHandle, PHY_IMR, regvalue);
    */
#endif // defined(USE_PHY_LAN8742)

#endif
}

#if defined(USE_NAT64)
/*
 * this function is called by stm32_tun_phy_tx, it should
 * - check packet integrity
 * - convert it from IPv6 to IPv4
 * - create NAT64 row in table
 * - create pbuf stucture that is compatible with lwip
 * - build packet to pbuf structure
 * - send it to lwip with original lwip function _eth_arch_netif_output_ipv4 (which should also make ARP requests etc.)
 * - call callbacks to app with status
 */
static int8_t stm32_eth_send(uint8_t *data_ptr, uint16_t data_len)
{
    /*Sanity Check*/
    if (data_len > ETH_MAX_ETH_PAYLOAD) {
        return -1;
    }
    /* Setup transfer */
    ip4_addr_t dest_ip;
    int8_t ret = nat64_convert_6to4(data_ptr,&data_len,&dest_ip,my_netif->ip_addr);
    if(ret==-2){
        driver_readiness_status_callback(NAT64_FULL, eth_interface_id);
        return -1;
    }else if(ret==-1){	//packet is not to NAT
    	return -1;
    }else{
        struct pbuf *mybuf;
        mybuf = pbuf_alloc(PBUF_TRANSPORT,data_len,PBUF_RAM);
        memcpy(mybuf->payload,data_ptr,data_len);
        mybuf->tot_len=data_len;
        mybuf->len=data_len;
        ret = _eth_arch_netif_output_ipv4(my_netif,mybuf,&dest_ip);
        if(ret != ERR_OK){
        	driver_readiness_status_callback(NAT64_SEND_ETH_FAIL, eth_interface_id);
        }else{
        	driver_readiness_status_callback(NAT64_SEND_ETH_OK, eth_interface_id);
        }
        pbuf_free(mybuf);
        mybuf = NULL;
    }

    return (ret == ERR_OK) ? 0 : -1;
}


int8_t stm32_tun_phy_tx(uint8_t *data_ptr, uint16_t data_len, uint8_t tx_handle,data_protocol_e data_flow)
{
	/*
	 * this callback is called by backhaul api
	 * to send data from lowpan to ethernet
	 */
    int retval = -1;

    if(data_len >= ENET_HDR_LEN){
        retval = stm32_eth_send(data_ptr, data_len);
    }

    (void)data_flow;
    (void)tx_handle;

   return retval;
}

static int8_t stm32_eth_phy_interface_state_control(phy_interface_state_e state, uint8_t not_required)
{
	/* we dont use state control
	 * tunneling driver has not any hardware feature to be controled
	 */
    switch(state){
        case PHY_INTERFACE_DOWN:
            break;
        case PHY_INTERFACE_UP:
            break;
        case PHY_INTERFACE_RESET:
            break;
        case PHY_INTERFACE_SNIFFER_STATE:
            /*TODO Allow promiscuous state here*/
            break;
        case PHY_INTERFACE_RX_ENERGY_STATE:
            /*Just to get rid of compiler warning*/
            break;

    }
    (void)not_required;

    return 0;
}

static int8_t stm32_eth_phy_address_write(phy_address_type_e address_type, uint8_t *address_ptr)
{
	/*
	 * this is to set MAC address
	 * it actually does nothing - tunneling driver doesnt need MAC adress
	 * real eth driver uses its own address
	 */
    int8_t retval = 0;

    switch(address_type){
        case PHY_MAC_48BIT:
        	//stm32_set_mac_48bit(address_ptr); /* betzw - WAS: stm32_eth_set_address(address_ptr);
        	                                    /* But once initialized, we cannot change MAC address in the driver!?!
        	 	 	 	 	 	 	 	 	   */
            break;
        case PHY_MAC_64BIT:
        case PHY_MAC_16BIT:
        case PHY_MAC_PANID:
            retval=-1;
            break;
    }

    return retval;
}

static uint8_t eth_driver_enabled = 0;

int8_t arm_tun_phy_device_register(uint8_t *mac_ptr, void (*driver_status_cb)(uint8_t, int8_t))
{
    if (eth_interface_id < 0) {

        eth_device_driver.PHY_MAC = mac_ptr;
        eth_device_driver.address_write = &stm32_eth_phy_address_write;

        eth_device_driver.driver_description = (const char*) "ETH";
        eth_device_driver.link_type = PHY_LINK_TUN;
        eth_device_driver.phy_MTU = ((uint32_t)1500U);
        eth_device_driver.phy_header_length = 0;
        eth_device_driver.phy_tail_length = 0;
        eth_device_driver.state_control = &stm32_eth_phy_interface_state_control;
        eth_device_driver.tx = &stm32_tun_phy_tx;
        eth_device_driver.phy_rx_cb = NULL;
        eth_device_driver.phy_tx_done_cb = NULL;
        eth_interface_id = arm_net_phy_register(&eth_device_driver);
        driver_readiness_status_callback = driver_status_cb;
        
        if (eth_interface_id < 0){
            EMAC_DEBUG("Ten Driver failed to register with Stack. RetCode=%i", eth_driver_enabled);
            driver_readiness_status_callback(0, eth_interface_id);
            return eth_interface_id;
        }
        eth_driver_enabled = 1;
    }
    //driver_readiness_status_callback(true, eth_interface_id);
    nat64_init_udp_table();
    nat64_init_tcp_table();
    return eth_interface_id;

/*
    if (!eth_driver_enabled) {
    	stm32_eth_arch_low_level_init();
#if !DEVICE_EMAC
        stm32_eth_arch_enable_interrupts();
#endif
        eth_driver_enabled = 1;
        driver_readiness_status_callback(link_currently_up, eth_interface_id);
#ifdef MBED_CONF_RTOS_PRESENT
        Eth_IRQ_Thread_Create();
#endif
        eventOS_timeout_ms(PHY_LinkStatus_Task, 500, NULL);
    }
    */
}


#endif /* USE_NAT64 */

/**
 * This function should do the actual transmission of the packet. The packet is
 * contained in the pbuf that is passed to the function. This pbuf
 * might be chained.
 *
 * @param netif the lwip network interface structure for this ethernetif
 * @param p the MAC packet to send (e.g. IP packet including MAC addresses and type)
 * @return ERR_OK if the packet could be sent
 *         an err_t value if the packet couldn't be sent
 *
 * @note Returning ERR_MEM here if a DMA queue of your MAC is full can lead to
 *       strange results. You might consider waiting for space in the DMA queue
 *       to become availale since the stack doesn't retry to send a packet
 *       dropped because of memory failure (except for the TCP timers).
 */

static err_t _eth_arch_low_level_output(struct netif *netif, struct pbuf *p)
{
    err_t errval;
    struct pbuf *q;
    uint8_t *buffer = (uint8_t*)(EthHandle.TxDesc->Buffer1Addr);
    __IO ETH_DMADescTypeDef *DmaTxDesc;
    uint32_t framelength = 0;
    uint32_t bufferoffset = 0;
    uint32_t byteslefttocopy = 0;
    uint32_t payloadoffset = 0;
    DmaTxDesc = EthHandle.TxDesc;
    bufferoffset = 0;

    sys_mutex_lock(&tx_lock_mutex);

    /* copy frame from pbufs to driver buffers */
    for (q = p; q != NULL; q = q->next) {
        /* Is this buffer available? If not, goto error */
        if ((DmaTxDesc->Status & ETH_DMATXDESC_OWN) != (uint32_t)RESET) {
            errval = ERR_USE;
            goto error;
        }

        /* Get bytes in current lwIP buffer */
        byteslefttocopy = q->len;
        payloadoffset = 0;

        /* Check if the length of data to copy is bigger than Tx buffer size*/
        while ((byteslefttocopy + bufferoffset) > ETH_TX_BUF_SIZE) {
            /* Copy data to Tx buffer*/
            memcpy((uint8_t*)((uint8_t*)buffer + bufferoffset), (uint8_t*)((uint8_t*)q->payload + payloadoffset), (ETH_TX_BUF_SIZE - bufferoffset));

            /* Point to next descriptor */
            DmaTxDesc = (ETH_DMADescTypeDef*)(DmaTxDesc->Buffer2NextDescAddr);

            /* Check if the buffer is available */
            if ((DmaTxDesc->Status & ETH_DMATXDESC_OWN) != (uint32_t)RESET) {
                errval = ERR_USE;
                goto error;
            }

            buffer = (uint8_t*)(DmaTxDesc->Buffer1Addr);

            byteslefttocopy = byteslefttocopy - (ETH_TX_BUF_SIZE - bufferoffset);
            payloadoffset = payloadoffset + (ETH_TX_BUF_SIZE - bufferoffset);
            framelength = framelength + (ETH_TX_BUF_SIZE - bufferoffset);
            bufferoffset = 0;
        }

        /* Copy the remaining bytes */
        memcpy((uint8_t*)((uint8_t*)buffer + bufferoffset), (uint8_t*)((uint8_t*)q->payload + payloadoffset), byteslefttocopy);
        bufferoffset = bufferoffset + byteslefttocopy;
        framelength = framelength + byteslefttocopy;
    }

    /* Prepare transmit descriptors to give to DMA */
    HAL_ETH_TransmitFrame(&EthHandle, framelength);

    errval = ERR_OK;

error:

    /* When Transmit Underflow flag is set, clear it and issue a Transmit Poll Demand to resume transmission */
    if ((EthHandle.Instance->DMASR & ETH_DMASR_TUS) != (uint32_t)RESET) {
        /* Clear TUS ETHERNET DMA flag */
        EthHandle.Instance->DMASR = ETH_DMASR_TUS;

        /* Resume DMA transmission*/
        EthHandle.Instance->DMATPDR = 0;
    }

    sys_mutex_unlock(&tx_lock_mutex);

    return errval;
}


/**
 * Should allocate a pbuf and transfer the bytes of the incoming
 * packet from the interface into the pbuf.
 *
 * @param netif the lwip network interface structure for this ethernetif
 * @return a pbuf filled with the received packet (including MAC header)
 *         NULL on memory error
 */
static struct pbuf * _eth_arch_low_level_input(struct netif *netif)
{
    struct pbuf *p = NULL;
    struct pbuf *q;
    uint16_t len = 0;
    uint8_t *buffer;
    __IO ETH_DMADescTypeDef *dmarxdesc;
    uint32_t bufferoffset = 0;
    uint32_t payloadoffset = 0;
    uint32_t byteslefttocopy = 0;
    uint32_t i = 0;


    /* get received frame */
    if (HAL_ETH_GetReceivedFrame(&EthHandle) != HAL_OK)
        return NULL;

    /* Obtain the size of the packet and put it into the "len" variable. */
    len = EthHandle.RxFrameInfos.length;
    buffer = (uint8_t*)EthHandle.RxFrameInfos.buffer;

    if (len > 0) {
        /* We allocate a pbuf chain of pbufs from the Lwip buffer pool */
        p = pbuf_alloc(PBUF_RAW, len, PBUF_POOL);
    }

    if (p != NULL) {
        dmarxdesc = EthHandle.RxFrameInfos.FSRxDesc;
        bufferoffset = 0;
        for (q = p; q != NULL; q = q->next) {
            byteslefttocopy = q->len;
            payloadoffset = 0;

            /* Check if the length of bytes to copy in current pbuf is bigger than Rx buffer size*/
            while ((byteslefttocopy + bufferoffset) > ETH_RX_BUF_SIZE) {
                /* Copy data to pbuf */
                memcpy((uint8_t*)((uint8_t*)q->payload + payloadoffset), (uint8_t*)((uint8_t*)buffer + bufferoffset), (ETH_RX_BUF_SIZE - bufferoffset));

                /* Point to next descriptor */
                dmarxdesc = (ETH_DMADescTypeDef*)(dmarxdesc->Buffer2NextDescAddr);
                buffer = (uint8_t*)(dmarxdesc->Buffer1Addr);

                byteslefttocopy = byteslefttocopy - (ETH_RX_BUF_SIZE - bufferoffset);
                payloadoffset = payloadoffset + (ETH_RX_BUF_SIZE - bufferoffset);
                bufferoffset = 0;
            }
            /* Copy remaining data in pbuf */
            memcpy((uint8_t*)((uint8_t*)q->payload + payloadoffset), (uint8_t*)((uint8_t*)buffer + bufferoffset), byteslefttocopy);
            bufferoffset = bufferoffset + byteslefttocopy;
        }
    }

    /* Release descriptors to DMA */
    /* Point to first descriptor */
    dmarxdesc = EthHandle.RxFrameInfos.FSRxDesc;
    /* Set Own bit in Rx descriptors: gives the buffers back to DMA */
    for (i = 0; i < EthHandle.RxFrameInfos.SegCount; i++) {
        dmarxdesc->Status |= ETH_DMARXDESC_OWN;
        dmarxdesc = (ETH_DMADescTypeDef*)(dmarxdesc->Buffer2NextDescAddr);
    }

    /* Clear Segment_Count */
    EthHandle.RxFrameInfos.SegCount = 0;

    /* When Rx Buffer unavailable flag is set: clear it and resume reception */
    if ((EthHandle.Instance->DMASR & ETH_DMASR_RBUS) != (uint32_t)RESET) {
        /* Clear RBUS ETHERNET DMA flag */
        EthHandle.Instance->DMASR = ETH_DMASR_RBUS;
        /* Resume DMA reception */
        EthHandle.Instance->DMARPDR = 0;
    }
    return p;
}

/**
 * This task receives input data
 *
 * \param[in] netif the lwip network interface structure
 */
static void _eth_arch_rx_task(void *arg)
{
    struct netif   *netif = (struct netif*)arg;
    struct pbuf    *p;
    static uint8_t bufpo[1500];		//buffer for lowpan
    static bool lock=0;
    while (1) {
        sys_arch_sem_wait(&rx_ready_sem, 0);
        p = _eth_arch_low_level_input(netif);
        if (p != NULL) {
        	NAT64row *row = nat64_check(p);
            if( row==NULL ){	//should it be sent to lowpan?
            	//not to NAT64 - this is original code
            	if (netif->input(p, netif) != ERR_OK) {
					pbuf_free(p);
					p = NULL;
				}
            	//end of original code
            }
            else{	//it should be sent to lowpan
            	uint16_t len=p->len;		//get data and len from pbuf
            	memcpy(bufpo,p->payload,p->len);
            	pbuf_free(p);				//free lwip pbuf
            	p = NULL;
            	nat64_convert_4to6(row,bufpo,&len);	//convert it
            	if(eth_device_driver.phy_rx_cb){
            		int8_t ret;					//and send it to lowpan
            		//this funtion probably blocks until it buffers data so we dont have to lock local buffer
            		ret = eth_device_driver.phy_rx_cb(bufpo, len, 0xff, 0, eth_interface_id);
            		if(ret != 0){				//and call callbacks to the app about send status
            			driver_readiness_status_callback(NAT64_SEND_LOWPAN_FAIL, eth_interface_id);
            		}
            		else{
            			driver_readiness_status_callback(NAT64_SEND_LOWPAN_OK, eth_interface_id);
            		}
            	}
            }
        }
    }
}

/*
 * return 0 - not enabled
 * return 1 - enabled
 */
static bool _autonego_enabled(){

    uint32_t reg = 0;

	if (HAL_ETH_ReadPHYRegister(&EthHandle, PHY_BCR, &reg) == HAL_OK) {

		EMAC_DEBUG("_autonego_enabled: BCR = 0x%08X\n", reg);

		// Autonegotiation enabled
    	if((reg&PHY_AUTONEGOTIATION)==PHY_AUTONEGOTIATION) {

    		EMAC_DEBUG("_autonego_enabled: autonego is enabled\n");

    		return true;

    	} else {

    		EMAC_DEBUG("_autonego_enabled: autonego is disabled\n");

    		return false;
    	}
    }

	EMAC_DEBUG("_autonego_enabled: autonego check error\n");

	return false;
}

/*
 * return 0 - not enabled (timeout)
 * return 1 - enabled
 */
static bool _perform_autonego(){

	uint32_t tickstart = 0U;
    uint32_t reg = 0;

    if(!_autonego_enabled()){
		EMAC_DEBUG("_perform_autonego: enabling autonego register\n");

		/* Enable Autonegotiation function */
		HAL_ETH_WritePHYRegister(&EthHandle, PHY_BCR, PHY_AUTONEGOTIATION);

		EMAC_DEBUG("_perform_autonego: autonego register enabled\n");
    } else {

    	EMAC_DEBUG("_perform_autonego: already enabled\n");

    	// todo: maybe restart
    }

	/*
	 * Wait for autonegotiation is completed - or timeout
	 */
	tickstart = HAL_GetTick();

	do {

		HAL_ETH_ReadPHYRegister(&EthHandle, PHY_BSR, &reg);

		/* Check for the Timeout */
		if((HAL_GetTick() - tickstart ) > ETH_TIMEOUT_AUTONEGO_COMPLETED){

			EMAC_DEBUG("_perform_autonego: BSR = 0x%08X\n", reg);

			EMAC_DEBUG("_perform_autonego: autonego perform timeout\n");

			return 0;
		}

		wait_ms(10);

	} while (((reg & PHY_AUTONEGO_COMPLETE) != PHY_AUTONEGO_COMPLETE));

	EMAC_DEBUG("_perform_autonego: autonego completed OK\n");

	return 1;
}

static bool _link_up(){

    uint32_t reg = 0;

#if defined(USE_PHY_DP83848)
	if (HAL_ETH_ReadPHYRegister(&EthHandle, PHY_SR, &reg) == HAL_OK) {
#elif defined(USE_PHY_LAN8742)
	if (HAL_ETH_ReadPHYRegister(&EthHandle, PHY_BSR, &reg) == HAL_OK) {
#endif

		EMAC_DEBUG("_link_up: BSR = 0x%08X\n", reg);

		/* bit PHY_LINKED_STATUS is ON */
		if ((reg & PHY_LINKED_STATUS)==PHY_LINKED_STATUS) {

			EMAC_DEBUG("_link_up: link is up\n");
			return true;

		} else {

			EMAC_DEBUG("_link_up: link is down\n");
			return false;
		}

	}

	EMAC_DEBUG("_link_up: determine error\n");

	return false;
}

/**
 * This task checks phy link status and updates net status
 *
 * \param[in] netif the lwip network interface structure
 */
static void _eth_arch_phy_task(void *arg)
{
    struct netif   *netif = (struct netif*)arg;

    int	link_previous = -1;

    uint32_t phyreg = 0;

    while (1) {

    	BEGIN:

    	/*
    	 * Check link layer change
    	 */
		if(_link_up()){

			// link was down and now is up
			if(link_previous == 0){

				EMAC_DEBUG("_loop: link changed to UP\n");

#define BYZANCE_DO_AUTONEGO

#ifdef BYZANCE_DO_AUTONEGO
				/*
				 * AUTONEGO ADVERTISEMENT
				 */
				// write autonego advertisement support
				if((HAL_ETH_WritePHYRegister(&EthHandle, 4, 0x01A1)) != HAL_OK) {
					EMAC_DEBUG("_loop: advertisement err\n");
					goto BEGIN;
				}

				// read it back
				if((HAL_ETH_ReadPHYRegister(&EthHandle, 4, &phyreg)) != HAL_OK) {
					EMAC_DEBUG("_loop: advertisement err\n");
					goto BEGIN;
				}

				EMAC_DEBUG("_loop: ANAR=0x%02X\n", phyreg);


				/*
				 * START AUTONEGO AND WAIT UNTIL DONE
				 */
				if(!_perform_autonego()){

					EMAC_DEBUG("_loop: autonego is not performed\n");

					goto BEGIN;

				}

				EMAC_DEBUG("_loop: autonego done!!!\n");

				/*
				 * READ PARTNERS AUTONEGO STATUS
				 */
				if((HAL_ETH_ReadPHYRegister(&EthHandle, 5, &phyreg)) != HAL_OK) {
					EMAC_DEBUG("_loop: advertisement err\n");
					goto BEGIN;
				}

				EMAC_DEBUG("_loop: ANPLAR=0x%02X\n", phyreg);

				/*
				 * READ FINAL AUTONEGO STATE
				 */
				// Read the result of the auto-negotiation
				if((HAL_ETH_ReadPHYRegister(&EthHandle, PHY_SR, &phyreg)) != HAL_OK) {
					EMAC_DEBUG("_loop: autonego result reading ERROR\n");
					goto BEGIN;
				}

				EMAC_DEBUG("_loop: autonego sr = 0x%02X\n", phyreg);

				// Configure the MAC with the Duplex Mode fixed by the auto-negotiation process
				if((phyreg & PHY_DUPLEX_STATUS) != (uint32_t)RESET){

					// Set Ethernet duplex mode to Full-duplex following the auto-negotiation
					EthHandle.Init.DuplexMode = ETH_MODE_FULLDUPLEX;
					EMAC_DEBUG("_loop: autonego result: duplex FULL\n");

				} else{
					// Set Ethernet duplex mode to Half-duplex following the auto-negotiation
					EthHandle.Init.DuplexMode = ETH_MODE_HALFDUPLEX;
					EMAC_DEBUG("_loop: autonego result: duplex HALF\n");
				}

				// Configure the MAC with the speed fixed by the auto-negotiation process
				if((phyreg & PHY_SPEED_STATUS) == PHY_SPEED_STATUS) {

					// Set Ethernet speed to 10M following the auto-negotiation
					EthHandle.Init.Speed = ETH_SPEED_10M;
					EMAC_DEBUG("_loop: autonego result: speed 10M\n");

				} else{

					// Set Ethernet speed to 100M following the auto-negotiation
					EthHandle.Init.Speed = ETH_SPEED_100M;
					EMAC_DEBUG("_loop: autonego result: speed 100M\n");

				}

			    HAL_ETH_ConfigMAC(&EthHandle, (ETH_MACInitTypeDef *) NULL);

			    HAL_ETH_Start(&EthHandle);

			    EMAC_DEBUG("_loop: start done!\n");
#endif

				tcpip_callback_with_block((tcpip_callback_fn)netif_set_link_up, (void*) netif, 1);

			}

			link_previous = 1;


		// link is currently down
		} else {

			// link was up and now is down
			if(link_previous == 1){

				EMAC_DEBUG("_loop: link changed to DOWN\n");

				tcpip_callback_with_block((tcpip_callback_fn)netif_set_link_down, (void*) netif, 1);
			}

			link_previous = 0;
		}

		/*
		HAL_ETH_ReadPHYRegister(&EthHandle, PHY_BSR, &reg);
	   	EMAC_DEBUG("_loop: BSR = 0x%08X\n", reg);

		HAL_ETH_ReadPHYRegister(&EthHandle, PHY_BCR, &reg);
   		EMAC_DEBUG("_loop: BCR = 0x%08X\n", reg);

   		HAL_ETH_ReadPHYRegister(&EthHandle, PHY_SR, &reg);
   		EMAC_DEBUG("_loop: CR = 0x%08X\n", reg);
   		*/

        osDelay(PHY_TASK_WAIT);
    }
}

/**
 * This function is the ethernet IPv4 packet send function. It calls
 * etharp_output after checking link status.
 *
 * \param[in] netif the lwip network interface structure for this lpc_enetif
 * \param[in] q Pointer to pbug to send
 * \param[in] ipaddr IP address
 * \return ERR_OK or error code
 */
#if LWIP_IPV4
static err_t _eth_arch_netif_output_ipv4(struct netif *netif, struct pbuf *q, const ip4_addr_t *ipaddr)
{
    /* Only send packet is link is up */
    if (netif->flags & NETIF_FLAG_LINK_UP) {
        return etharp_output(netif, q, ipaddr);
    }
    return ERR_CONN;
}
#endif

/**
 * This function is the ethernet packet send function. It calls
 * etharp_output after checking link status.
 *
 * \param[in] netif the lwip network IPv6 interface structure for this lpc_enetif
 * \param[in] q Pointer to pbug to send
 * \param[in] ipaddr IP address
 * \return ERR_OK or error code
 */
#if LWIP_IPV6
static err_t _eth_arch_netif_output_ipv6(struct netif *netif, struct pbuf *q, const ip6_addr_t *ipaddr)
{
    /* Only send packet is link is up */
    if (netif->flags & NETIF_FLAG_LINK_UP) {
        return ethip6_output(netif, q, ipaddr);
    }
    return ERR_CONN;
}
#endif

/**
 * Should be called at the beginning of the program to set up the
 * network interface.
 *
 * This function should be passed as a parameter to netif_add().
 *
 * @param[in] netif the lwip network interface structure for this lpc_enetif
 * @return ERR_OK if the loopif is initialized
 *         ERR_MEM if private data couldn't be allocated
 *         any other err_t on error
 */
err_t eth_arch_enetif_init(struct netif *netif)
{
    /* set MAC hardware address */
    netif->hwaddr_len = ETH_HWADDR_LEN;

    /* maximum transfer unit */
    netif->mtu = 1500;

    /* device capabilities */
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;

#if LWIP_NETIF_HOSTNAME
    /* Initialize interface hostname */
    netif->hostname = "lwipstm32";
#endif /* LWIP_NETIF_HOSTNAME */

    netif->name[0] = 'e';
    netif->name[1] = 'n';

#if LWIP_IPV4
    netif->output = _eth_arch_netif_output_ipv4;
    netif->flags |= NETIF_FLAG_IGMP;
#endif
#if LWIP_IPV6
    netif->output_ip6 = _eth_arch_netif_output_ipv6;
    netif->flags |= NETIF_FLAG_MLD6;
#endif

    netif->linkoutput = _eth_arch_low_level_output;

    /* semaphore */
    sys_sem_new(&rx_ready_sem, 0);

    sys_mutex_new(&tx_lock_mutex);

    /* task */
    sys_thread_new("stm32_emac_rx_thread", _eth_arch_rx_task, netif, 1024, RECV_TASK_PRI);
    sys_thread_new("stm32_emac_phy_thread", _eth_arch_phy_task, netif, DEFAULT_THREAD_STACKSIZE, PHY_TASK_PRI);

    /* initialize the hardware */
    _eth_arch_low_level_init(netif);

    return ERR_OK;
}

void eth_arch_enable_interrupts(void)
{
    HAL_NVIC_SetPriority(ETH_IRQn, 0x7, 0);
    HAL_NVIC_EnableIRQ(ETH_IRQn);
}

void eth_arch_disable_interrupts(void)
{
    NVIC_DisableIRQ(ETH_IRQn);
}

/** This returns a unique 6-byte MAC address, based on the device UID
*  This function overrides hal/common/mbed_interface.c function
*  @param mac A 6-byte array to write the MAC address
*/

void mbed_mac_address(char *mac) {
    if (mbed_otp_mac_address(mac)) {
        return;
    } else {
        mbed_default_mac_address(mac);
    }
    return;
}

__weak uint8_t mbed_otp_mac_address(char *mac) {
    return 0;
}

void mbed_default_mac_address(char *mac) {
    unsigned char ST_mac_addr[3] = {0x00, 0x80, 0xe1}; // default STMicro mac address

    // Read unic id
#if defined (TARGET_STM32F2)
    uint32_t word0 = *(uint32_t *)0x1FFF7A10;
#elif defined (TARGET_STM32F4)
    uint32_t word0 = *(uint32_t *)0x1FFF7A10;
#elif defined (TARGET_STM32F7)
    uint32_t word0 = *(uint32_t *)0x1FF0F420;
#else
    #error MAC address can not be derived from target unique Id
#endif

    mac[0] = ST_mac_addr[0];
    mac[1] = ST_mac_addr[1];
    mac[2] = ST_mac_addr[2];
    mac[3] = (word0 & 0x00ff0000) >> 16;
    mac[4] = (word0 & 0x0000ff00) >> 8;
    mac[5] = (word0 & 0x000000ff);

    return;
}

#endif //ETH_SUCCESS

#endif // LWIP_ARP || LWIP_ETHERNET

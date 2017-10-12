/*
 * NAT64Dri.cpp
 *
 *  Created on: 8. 6. 2017
 *      Author: martin
 */
#include "nat64_dri.h"
#include "pbuf.h"
const uint8_t nat64_prefix[] = NAT_PREFIX;

NAT64row nat_list[NAT64_LIST_SIZE];
NAT64row nat_udp_list[NAT64_LIST_SIZE];
NAT64row nat_tcp_list[NAT64_LIST_SIZE];
uint16_t nat64_index=0;

NAT64row nat_tcp_list[NAT64_LIST_SIZE];

void nat64_init_tcp_table(){
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++){
        nat_tcp_list[i].pseudoport=NAT64_TCP_PORT_START+i;
    }
}

void nat64_tcp_del(uint16_t index){
    if(index >= NAT64_LIST_SIZE)
        return;
    nat_tcp_list[index].in_use = 0;
}

void nat64_feed(uint32_t feed){
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++){
        if(nat_tcp_list[i].in_use){
            nat_tcp_list[i].timeout+=feed;
            if(nat_tcp_list[i].timeout>NAT64_TIMEOUT){
                printf("tcp timeout exceeded for row %d\n",i);
                nat64_tcp_del(i);
            }
        }
        if(nat_udp_list[i].in_use){
			nat_udp_list[i].timeout+=feed;
			if(nat_udp_list[i].timeout>NAT64_TIMEOUT){
				printf("udp timeout exceeded for row %d\n",i);
				nat64_udp_del(i);
			}
		}
    }
}

uint16_t nat64_tcp_add(uint32_t ipv4,uint16_t port4,uint16_t port6, uint8_t *ipv6){
    uint16_t free_index=0;
    while(nat_tcp_list[free_index].in_use == 1 && free_index < NAT64_LIST_SIZE){
        free_index++;
    }
    if(free_index == NAT64_LIST_SIZE){
        printf("nat table is full\n");
        return 0;
    }
    nat_tcp_list[free_index].ipv4=ipv4;
    nat_tcp_list[free_index].port4=port4;
    nat_tcp_list[free_index].port6=port6;
    memcpy(nat_tcp_list[free_index].ipv6,ipv6,16);
    nat_tcp_list[free_index].in_use = 1;
    nat_tcp_list[free_index].timeout = 0;
    return nat_tcp_list[free_index].pseudoport;
}

uint16_t nat64_tcp_find_or_add(uint32_t ipv4,uint16_t port4,uint16_t port6, uint8_t *ipv6){
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++){
        if(nat_tcp_list[i].in_use)
            if(nat_tcp_list[i].port6 == port6)
                if(nat_tcp_list[i].port4 == port4)
                    if(nat_tcp_list[i].ipv4 == ipv4)
                        if(memcmp(ipv6,nat_tcp_list[i].ipv6,16)==0){
                        	ipv6,nat_tcp_list[i].timeout=0;
                            return nat_tcp_list[i].pseudoport;
                        }


    }
    return nat64_tcp_add(ipv4,port4,port6,ipv6);
}

NAT64row* nat64_tcp_find(uint32_t ipv4,uint16_t port4,uint16_t pseudoport){
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++){
        if(nat_tcp_list[i].in_use)
            if(nat_tcp_list[i].pseudoport == pseudoport)
                if(nat_tcp_list[i].port4 == port4)
                    if(nat_tcp_list[i].ipv4 == ipv4){
                    	nat_tcp_list[i].timeout=0;
                    	return &nat_tcp_list[i];
                    }


    }
    return NULL;
}

uint16_t nat64_tcp_check(uint32_t ipv4,uint16_t port4,uint16_t pseudoport){
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++){
        if(nat_tcp_list[i].in_use)
            if(nat_tcp_list[i].pseudoport == pseudoport)
                if(nat_tcp_list[i].port4 == port4)
                    if(nat_tcp_list[i].ipv4 == ipv4)
                        return 1;
    }
    return 0;
}

void nat64_print_tcp_table(){
	printf("tcp nat table\n");
    uint16_t j=0;
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++ ){
        if(nat_tcp_list[i].in_use){
            printf("row %d pseudoport %d port4 %d port6 %d timeout %d\n",j,nat_tcp_list[i].pseudoport,nat_tcp_list[i].port4,nat_tcp_list[i].port6,nat_tcp_list[i].timeout);
            j++;
        }
    }
    return;
}

/*
 * nat64_convert_4to6_tcp converts packet from IPv4 to IPv6 with tcp payload
 * data are stored into the same buffer and len is modified
 * rules (IPv6 address and ports) are given by specified NAT64row which is generated
 * when first packet is recieved from IPv6
 */

uint8_t nat64_convert_4to6_tcp(NAT64row *myrow,uint8_t *p, uint16_t *len){
	if(*len<52){
		printf("warn: TCP datagram too short\n");
		return 0;
	}
	uint16_t payload_len=((p[16]<<8)|p[17])-20;
	if(payload_len+14+20 > *len){		//14 - Ethernet header, 20 IP header; it doesnt have to be eaqual, frame can have some padding bytes
		printf("w\n");
	}
	uint8_t buf[100];
	memset(buf,0,sizeof(buf));
	buf[2]=0x86; buf[3]=0xdd;			//ipv6 identificator
	buf[4]=0x60;memset(&buf[5],0,3);	//ip version=6, no flags

	buf[8]=payload_len>>8;
	buf[9]=payload_len&0xff;//8-9 len
	buf[10]=6;				//tcp
	buf[11]=128;			//hop-limit
	memcpy(&buf[12],nat64_prefix,sizeof(nat64_prefix));		//fill source IP with prefix
	memcpy(&buf[24],&myrow->ipv4,4);
	memcpy(&buf[28],myrow->ipv6,16);						//fill dest address
	memmove(&p[44],&p[34],*len-34);							//44 - data start
	*len+=10;
	memcpy(p,buf,44);			//fill header
	p[46]=myrow->port6>>8;		//fill port
	p[47]=(myrow->port6)&0x00ff;
	//tcp checksum calculation
	//pseudo-header
	uint32_t header=0,sum=0;
	for(uint8_t i=0; i<16;i++){
		header+=(p[12+2*i]<<8)|p[12+2*i+1];
	}
	header+=6;	//protocol type TCP
	header+=payload_len;//*len-44;	//length
	memset(&p[60],0,2);	//checksum is zero
	uint16_t half=payload_len>>1;
	for(uint16_t i=0; i<half;i++){
		sum+=(p[44+2*i]<<8)|p[44+2*i+1];
		if (sum & 0x80000000)
			sum = (sum & 0xFFFF) + (sum >> 16);
	}
	if((payload_len)%2){	//if num of data bytes is even, add padding byte (only for calculation purpose)
		sum+=((p[44+payload_len-1]<<8)&0xff00);
	}
	sum+=header;
	while (sum >> 16)	//lets add it to be 16 bits
		sum = (sum & 0xFFFF) + (sum >> 16);
	uint16_t nsum=(uint16_t)~sum;	//negation
	p[60]=(nsum&0xff00)>>8;		//write checksum
	p[61]=nsum&0x00ff;
	return 1;
}

NAT64row *nat64_udp_find(uint32_t ipv4,uint16_t port4,uint16_t pseudoport){
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++){
        if(nat_udp_list[i].in_use)
            if(nat_udp_list[i].pseudoport == pseudoport)
                if(nat_udp_list[i].port4 == port4)
                    if(nat_udp_list[i].ipv4 == ipv4)
                    	return &nat_udp_list[i];


    }

    return NULL;
}

/*
 * nat64_convert_4to6 converts packet from IPv4 to IPv6 with tcp or udp payload
 * data are stored into the same buffer and len is modified
 * it finds tries to find right row in NAT64 table
 * - in case row is not found, it returns 0
 * - in case row is found it calls nat64_convert_4to6_tcp to convert tcp or converts udp datagram
 */
int8_t nat64_convert_4to6(NAT64row *myrow,uint8_t *p, uint16_t *len){
	//check packet len integrity
	if(*len<42){	//todo check len with len in IP len payload
		return 0;
	}
	uint32_t src_ip;
	memcpy(&src_ip,p+26,4);
	uint8_t type=p[23];
	uint16_t dest_port=(p[36]<<8)|p[37];
	uint16_t source_port=(p[34]<<8)|p[35];
	//NAT64row *myrow;
	if(type == 17){

		//myrow=nat64_udp_find(src_ip,source_port,dest_port);
	}
	if(type == 6){
		//myrow=nat64_tcp_find(src_ip,source_port,dest_port);
		return nat64_convert_4to6_tcp(myrow,p,len);
	}
	if(myrow==NULL){	//packet didnt matched
		return 0;
	}

	//todo separete UDP to other function as tcp
	uint8_t buff[200]={0};
	memcpy(buff,p,14);		//fill ethernet frame
	buff[12]=0x86;
	buff[13]=0xdd;			//next is IPv6
	buff[14]=0x60;			//fill ipv6 type
	memcpy(buff+18,p+38,2);		//fill length
	buff[20]=17;		//next header UDP
	buff[21]=64;		//hop limit
	memcpy(buff+22,nat64_prefix,sizeof(nat64_prefix));	//fill nat prefix
	memcpy(buff+22+12,&src_ip,4);						//append IPV4 at the end of IPv6 address
	memcpy(buff+38,myrow->ipv6,16);						//fill destination address
	uint16_t l=(p[38]<<8)|p[39];						//len in UDP
	memcpy(&buff[54],&myrow->port4,2);
	buff[54]=myrow->port4>>8;							//src port from table
	buff[55]=myrow->port4&0xff;
	buff[56]=myrow->port6>>8;							//dest port from table
	buff[57]=myrow->port6&0xff;
	memcpy(&buff[58],p+38,2);						//fill length
	const uint8_t macadd[]={0x00,0x80,0xe1,0x37,0x00,0x19};		//this is workaround - fill MAC to not be NULL or 0xff
	memcpy(buff,macadd,6);
	//printf("len is %d\n",l);
	memcpy(buff+62,p+42,l-8);						//copy data bytes to UDP dgram

	memcpy(p,buff+10,44+l);							//copy all buffer to send buffer
	*len=44+l;										//change length

	//calculate UDP checksum
	uint32_t sum=0;
	uint32_t header=0;
	//sum of uint16 in IPv6 adresses
	for(uint16_t i=0;i<16;i++){
		header=(p[12+2*i]<<8)|p[12+2*i+1];
		sum+=header;
	}
	sum+=17+l;		//add length and UDP type fields - IPv6 prototype header
	header=0;		//lets start calculate UDP header sum
	header+=(p[44]<<8)|p[45];	//add ports
	header+=(p[46]<<8)|p[47];
	header+=l;		//again add length
	for(uint8_t i=0;i<(l-8)>>1;i++){	//sum all data bytes
		header+=((p[52+2*i]<<8)&0xff00)|(p[52+2*i+1]&0x00ff);
		if (header & 0x80000000)
			header = (header & 0xFFFF) + (header >> 16);
	}
	if(l%2){	//if num of data bytes is even, add padding byte (only for calculation purpose)
		header+=((p[44+l-1]<<8)&0xff00);
	}
	sum+=header;	//add IPv6 header sum and UDP heade+datar sum
	while (sum >> 16)	//lets add it to be 16 bits
		sum = (sum & 0xFFFF) + (sum >> 16);
	uint16_t nsum=(uint16_t)~sum;	//negation
	p[50]=(nsum&0xff00)>>8;		//write checksum
	p[51]=nsum&0x00ff;
	return 1;
}
/*
 * nat64_convert_6to4_tcp converts IPv6 tcp datagrams to IPv4 tcp datagrams
 * receives pointer to buffer and len of data, it modifies both (new packet is stored in the same buffer as original)
 * it also receives pointer to dest_addr, which should be filled (needed for ARP requests in lwip IPv6 address without NAT64 prefix)
 * src ipv4 addr is filled as src ip in IPv4 packet
*/
int8_t nat64_convert_6to4_tcp(uint8_t *p, uint16_t *len,ip4_addr_t *dest_ip,ip4_addr_t src){
	uint16_t max_size=*len;
	uint16_t src_port=(p[44]<<8)|p[45];
	uint16_t dest_port=(p[46]<<8)|p[47];
	uint32_t ipv4;
	memcpy(&ipv4,&p[40],4);
	uint16_t pseudoport = nat64_tcp_find_or_add(ipv4,dest_port,src_port,&p[12]);
	if(pseudoport == 0 ){
		return -2;	//NAT64 table is full
	}
	memmove(p+10,p,max_size);	//add padding for mac addrs etc
	//fill IPv4 things
	p[0]=0x45;					//ipv4, header len=20B
	p[1]=0x00;					//no services, framgentation etc
	uint16_t tot_len=max_size-24;
	p[2]=tot_len>>8;
	p[3]=tot_len&0xff;
	memset(&p[4],0x00,4);		//no fragmentation
	p[8]=0x80;					//ttl
	p[9]=0x06;					//udp - změnit dle typu
	memset(&p[10],0,2);			//no ipv4 checksum
	memcpy(&p[12],&src,4);		//fill src ip addre
	memcpy(&p[16],&ipv4,4);		//fill dest ip addr
	memcpy(&dest_ip->addr,&ipv4,4);
	//fill tcp things
	memmove(&p[20],&p[54],max_size-24);	//shift data
	p[20]=pseudoport>>8;
	p[21]=pseudoport&0x00ff;
	max_size-=20;
	*len=max_size;
	*len-=4;
	return 0;
}

void nat64_init_udp_table(){
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++){
        nat_udp_list[i].pseudoport=NAT64_UDP_PORT_START+i;
    }
}

uint16_t nat64_udp_check(uint32_t ipv4,uint16_t port4,uint16_t pseudoport){
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++){
        if(nat_udp_list[i].in_use)
            if(nat_udp_list[i].pseudoport == pseudoport)
                if(nat_udp_list[i].port4 == port4)
                    if(nat_udp_list[i].ipv4 == ipv4)
                        return 1;


    }

    return 0;
}

void nat64_udp_del(uint16_t index){
    if(index >= NAT64_LIST_SIZE)
        return;
    nat_udp_list[index].in_use = 0;
}

uint16_t nat64_udp_add(uint32_t ipv4,uint16_t port4,uint16_t port6, uint8_t *ipv6){
    uint16_t free_index=0;
    while(nat_udp_list[free_index].in_use == 1 && free_index < NAT64_LIST_SIZE){
        free_index++;
    }
    if(free_index == NAT64_LIST_SIZE){
        printf("nat table is full\n");
        return 0;
    }
    nat_udp_list[free_index].ipv4=ipv4;
    nat_udp_list[free_index].port4=port4;
    nat_udp_list[free_index].port6=port6;
    memcpy(nat_udp_list[free_index].ipv6,ipv6,16);
    nat_udp_list[free_index].in_use = 1;
    nat_udp_list[free_index].timeout = 0;
    return nat_udp_list[free_index].pseudoport;
}

uint16_t nat64_udp_find_or_add(uint32_t ipv4,uint16_t port4,uint16_t port6, uint8_t *ipv6){
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++){
        if(nat_udp_list[i].in_use)
            if(nat_udp_list[i].port6 == port6)
                if(nat_udp_list[i].port4 == port4)
                    if(nat_udp_list[i].ipv4 == ipv4)
                        if(memcmp(ipv6,nat_udp_list[i].ipv6,16)==0)
                            return nat_udp_list[i].pseudoport;


    }

    return nat64_udp_add(ipv4,port4,port6,ipv6);
}

void nat64_print_udp_table(){
    uint16_t j=0;
    for(uint16_t i=0; i<NAT64_LIST_SIZE; i++ ){
        if(nat_udp_list[i].in_use){
            printf("row %d pseudoport %d port4 %d port6 %d\n",j,nat_udp_list[i].pseudoport,nat_udp_list[i].port4,nat_udp_list[i].port6);
            j++;
        }
    }
    return;
}

/*
 * nat64_check checks if packet stored in pbuf should be sent to NAT64
 * it compares ports and IPv4 src address with NAT table
 */

NAT64row *nat64_check(struct pbuf *p){
	uint32_t src_ip;
	uint8_t *po = (uint8_t*)p->payload;
	memcpy(&src_ip,po+26,4);
	uint8_t type=po[23];
	uint16_t dest_port=(po[36]<<8)|po[37];
	uint16_t source_port=(po[34]<<8)|po[35];
	if(type == 17){
		return nat64_udp_find(src_ip,source_port,dest_port);
	}
	if(type == 6){
		return nat64_tcp_find(src_ip,source_port,dest_port);
	}
	return NULL;
}



/*
 * nat64_convert_6to4 should convert IPv6 packet to IPv4 (udp, for tcp nat64_convert_6to4_tcp is called)
 * it should fill dest_ip with IPv4 destination address (IPv6 without NAT64 prefix)
 * it should use src IPv4 as src in IPv4 header
 * buffer p and len are modified (IPv6 packet is replaced with IPv4 packet)
 */

uint8_t nat64_convert_6to4(uint8_t *p, uint16_t *len,ip4_addr_t *dest_ip,ip4_addr_t src){
	//nat64_print_udp_table();
	//nat64_print_tcp_table();
	uint8_t is_nat=1;
	for(uint8_t i=0; i< sizeof(nat64_prefix);i++){
		if(nat64_prefix[i] != p[28+i])	//check if dest addr is NAT64-prefixed
			is_nat=0;
	}
	if(p[10] != 17 && p[10] != 6)
		is_nat=0;
	if(!is_nat){
		//printf("recieved packet not to nat\n");
		return -1;	//not to nat
	}
	if(p[10]==6){
		return nat64_convert_6to4_tcp(p,len,dest_ip,src);
	}
	//todo separete UDP to other function as tcp
	memmove(p+10,p,*len);
	uint32_t ipv4;
	uint16_t l=p[59]|(p[58]<<8);
	memcpy(&ipv4,p+50,4);
	memcpy(&dest_ip->addr,p+50,4);
	uint16_t ports = (p[54]<<8)|p[55];
	uint16_t portd = (p[56]<<8)|p[57];
	uint16_t pseudoport = nat64_udp_find_or_add(ipv4,portd,ports,&p[22]);
	if(pseudoport == 0 ){
		return -2;	//NAT64 table is full
	}
	p[0]=0x45;					//ipv4, header len=20B
	p[1]=0x00;					//no services, framgentation etc
	uint16_t tot_len = l+20;
	p[2]=(tot_len&0xff00)>>8; p[3]=tot_len&0xff;	//total len
	memset(&p[4],0x00,4);		//no fragmentation
	p[8]=0x80;					//ttl
	p[9]=0x11;					//udp - změnit dle typu
	memset(&p[10],0,2);			//no ipv4 checksum
	memcpy(&p[12],&src,4);		//fill src ip addre
	memcpy(&p[16],&ipv4,4);		//fill dest ip addr
	memmove(&p[20],&p[54],l);	//shift data
	p[20]=pseudoport>>8;
	p[21]=pseudoport&0x00ff;
	*len=tot_len;
	return 0;
}

/*
 * nat64_create_row should create row in nat64 table
 * in case table is full, it returns 0
 * othervise it returns pseudoport number, which should be unique on the border router
 */
/*
uint16_t nat64_create_row(uint32_t ipv4, uint8_t *ipv6, uint16_t portd4, uint16_t port6,uint8_t type){
	//check if row exist
	for(uint8_t i=0; i<NAT64_LIST_SIZE;i++){
		if(nat_list[i].ipv4==ipv4){
			if(portd4==nat_list[i].port4 && port6==nat_list[i].port6){
				if(memcmp(ipv6,nat_list[i].ipv6,16)==0){
					return nat_list[i].pseudoport;	//in case it does, return pseudo port
				}
			}
		}
	}
	//in case it doesnt, create row and return its pseudo port
	if(nat64_index>=NAT64_LIST_SIZE)
		return 0;		//too many rows
	//create new row
	memcpy(&nat_list[nat64_index].ipv4,&ipv4,4);
	memcpy(nat_list[nat64_index].ipv6,ipv6,16);
	nat_list[nat64_index].port4=portd4;
	nat_list[nat64_index].port6=port6;
	uint16_t pseudoport=START_PORT+nat64_index;	//todo generating pseudoport
	nat_list[nat64_index].pseudoport=pseudoport;
	nat_list[nat64_index].type=type;
	nat64_index++;
	return pseudoport;
}

void nat64_print_table(){
	for(uint8_t i=0; i<nat64_index; i++){
		printf("ipv4 %x\ttype %d\tport1 %d\tport2 %d\tpseudoport %d\t ipv6 ",nat_list[i].ipv4,nat_list[i].type,nat_list[i].port4,nat_list[i].port6,nat_list[i].pseudoport);
		for(uint8_t j=0; j<16;j++)
			printf("%02x",nat_list[i].ipv6[j]);
		printf("\n");
	}
}

*/






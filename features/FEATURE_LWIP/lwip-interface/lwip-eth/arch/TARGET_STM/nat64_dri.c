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
uint16_t nat64_index=0;

uint8_t nat64_convert_4to6_tcp(NAT64row *myrow,uint8_t *p, uint16_t *len){

	//printf("converting from IPv4 to IPv6 TCP len %d\n",*len);
	if(*len<52){
		printf("warn: TCP datagram too short\n");
		return 0;
	}
	uint16_t payload_len=((p[16]<<8)|p[17])-20;
	if(payload_len+14+20 > *len){		//14 - Ethernet header, 20 IP header; it doesnt have to be eaqual, frame can have some padding bytes
		printf("w\n");
	}
	//printf("t%d\n",payload_len);
	uint8_t buf[100];
	memset(buf,0,sizeof(buf));
	buf[2]=0x86; buf[3]=0xdd;			//ipv6 identificator
	buf[4]=0x60;memset(&buf[5],0,3);	//ip version=6, no flags
	//uint16_t payload_len=((p[16]<<8)|p[17])-20;//*len-34;
	//printf("payload len is %d in header %d\n",payload_len,(p[16]<<8)|p[17]);

	buf[8]=payload_len>>8;
	buf[9]=payload_len&0xff;//8-9 len
	buf[10]=6;				//tcp
	buf[11]=128;			//hop-limit
	memcpy(&buf[12],nat64_prefix,sizeof(nat64_prefix));		//fill source IP with prefix
	memcpy(&buf[24],&myrow->ipv4,4);
	memcpy(&buf[28],myrow->ipv6,16);						//fill dest address
	memmove(&p[44],&p[34],*len-34);							//44 - data start
	*len+=10;
	//return 1;
	memcpy(p,buf,44);			//fill header
	//printf("dest port %d\n",myrow->port6);
	p[46]=myrow->port6>>8;		//fill port
	p[47]=(myrow->port6)&0x00ff;

	//p[51]-=2;

	//return 1;
	//tcp checksum calculation
	//pseudo-header
	//printf("checksum\n");
	uint32_t header=0,sum=0;
	for(uint8_t i=0; i<16;i++){
		header+=(p[12+2*i]<<8)|p[12+2*i+1];
	}
	header+=6;	//protocol type TCP
	header+=payload_len;//*len-44;	//length
	memset(&p[60],0,2);	//checksum is zero
	uint16_t half=payload_len>>1;
	for(uint16_t i=0; i<half;i++){
		//printf("byte: %d\n",i>>1);
		sum+=(p[44+2*i]<<8)|p[44+2*i+1];
		if (sum & 0x80000000)
			sum = (sum & 0xFFFF) + (sum >> 16);
	}

	/*	uint16_t *buf16=&p[44];
	for(uint8_t i=0; i<half;i++){
			sum+=*buf16++;
			if (sum & 0x80000000)
				sum = (sum & 0xFFFF) + (sum >> 16);
		}*/

	if((payload_len)%2){	//if num of data bytes is even, add padding byte (only for calculation purpose)
		sum+=((p[44+payload_len-1]<<8)&0xff00);
	}
	sum+=header;
	while (sum >> 16)	//lets add it to be 16 bits
		sum = (sum & 0xFFFF) + (sum >> 16);
	uint16_t nsum=(uint16_t)~sum;	//negation
	p[60]=(nsum&0xff00)>>8;		//write checksum
	p[61]=nsum&0x00ff;
	/*for(uint16_t i=0; i<*len; i++){
		printf("%2d: %02x  ",i,p[i]);
		if(i%4==3 && i!=0)
			printf("\t");
		if(i%8==7 && i!=0)
			printf("\n");
	}
	printf("\n");*/
	//*len-=2;
	//printf("calculated\n");
	return 1;
}

uint8_t nat64_convert_4to6(uint8_t *p, uint16_t *len){
	//printf("4to6 called\n");
	//return 0;
	//check packet len integrity
	if(*len<42){
		return 0;
		printf("warn: packet too short\n");
	}
	uint32_t src_ip;
	memcpy(&src_ip,p+26,4);
	uint8_t type=p[23];
	//printf("received type %d len %d\n",p[23],*len);
	uint16_t dest_port=(p[36]<<8)|p[37];
	uint16_t source_port=(p[34]<<8)|p[35];
	NAT64row *myrow=NULL;
	for(uint8_t i=0; i< nat64_index; i++){
		if( dest_port==nat_list[i].pseudoport && nat_list[i].port4==source_port && type==nat_list[i].type){//nat_list[i].ipv4==src_ip &&	//if pseudoport, port and type marches
			//printf("info: IPv4 packet matches to NAT64 %d\n",nat_list[i].type);
			myrow=&nat_list[i];	//set pointer to matched row
		}
	}
	//printf("returning\n");
	if(myrow==NULL){	//packet didnt matched
		return 0;
	}

	//printf("t%d\n",*len);
	//printf("converting packet\n");
	if(myrow->type == 6){
		return nat64_convert_4to6_tcp(myrow,p,len);
	}/*
	for(uint16_t i=0;i<*len;i++){
		printf("%02x ",p[i]);
	if(i%4==3 && i!=0)
		printf("\t");
	if(i%8==7 && i!=0)
		printf("\n");
	}
	printf("\n");*/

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

uint8_t nat64_convert_6to4_tcp(uint8_t *p, uint16_t *len,ip4_addr_t *dest_ip,ip4_addr_t src){

	uint16_t max_size=*len;
	//printf("len is %d\n",max_size);
	/*
	printf("len is %d\n",max_size);
	for(uint16_t i=0; i<max_size; i++){
		printf("%2d: %02x  ",i,p[i]);
		if(i%4==3 && i!=0)
			printf("\t");
		if(i%8==7 && i!=0)
			printf("\n");
	}
	printf("\n");*/
	uint16_t src_port=(p[44]<<8)|p[45];
	uint16_t dest_port=(p[46]<<8)|p[47];
	uint32_t ipv4;
	memcpy(&ipv4,&p[40],4);
	uint16_t pseudoport = nat64_create_row(ipv4,&p[12],dest_port,src_port,p[10]);
	if(pseudoport == 0 ){
		printf("warn: NAT64 table is full\n");
		return -2;	//NAT64 table is full
	}
	memmove(p+10,p,max_size);	//add padding for mac addrs etc
	//fill IPv4 things
	//p[12]=0x08; p[13]=0x00;		//type ipv4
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
	//printf("copying %d\n",max_size-24);
	memmove(&p[20],&p[54],max_size-24);	//shift data
	p[20]=pseudoport>>8;
	p[21]=pseudoport&0x00ff;
	max_size-=20;
	*len=max_size;


	//uint8_t mac1[]={0xc8,0xd3,0xff,0xcd,0x0f,0xb5};

	//memcpy(p,mac1,6);
	//memcpy(&p[6],mac1,4);
	//printf("\n");
	*len-=4;
	/*
	for(uint16_t i=0; i<*len; i++){
			printf("%2d: %02x  ",i,p[i]);
			if(i%4==3 && i!=0)
				printf("\t");
			if(i%8==7 && i!=0)
				printf("\n");
	}*/
	return 0;
}

uint8_t nat64_check(struct pbuf *p){
	uint32_t src_ip;
	uint8_t *po = (uint8_t*)p->payload;
	memcpy(&src_ip,po+26,4);
	uint8_t type=po[23];
	uint16_t dest_port=(po[36]<<8)|po[37];
	uint16_t source_port=(po[34]<<8)|po[35];
	for(uint8_t i=0; i< nat64_index; i++){
		if( dest_port==nat_list[i].pseudoport && nat_list[i].port4==source_port && type==nat_list[i].type){//nat_list[i].ipv4==src_ip &&	//if pseudoport, port and type marches
			return 1;
		}
	}
	return 0;
}

uint8_t nat64_convert_6to4(uint8_t *p, uint16_t *len,ip4_addr_t *dest_ip,ip4_addr_t src){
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
	printf("info: recieved packet to NAT type %d len %d\n",p[10],*len);
	/*for(uint16_t i=0; i<*len; i++){
		printf("%2d: %02x  ",i,p[i]);
		if(i%4==3 && i!=0)
			printf("\t");
		if(i%8==7 && i!=0)
			printf("\n");
	}*/
	printf("\n");
	if(p[10]==6){
		//printf("parsing TCP\n");
		return nat64_convert_6to4_tcp(p,len,dest_ip,src);
	}
	memmove(p+10,p,*len);
	uint32_t ipv4;
	uint16_t l=p[59]|(p[58]<<8);
	memcpy(&ipv4,p+50,4);
	memcpy(&dest_ip->addr,p+50,4);
	//printf("dest ip is %x\n",dest_ip->addr);
	uint16_t ports = (p[54]<<8)|p[55];
	uint16_t portd = (p[56]<<8)|p[57];
	//printf("creating row\n");
	uint16_t pseudoport = nat64_create_row(ipv4,&p[22],portd,ports,p[20]);
	//printf("pseoudo port n is %d\n",pseudoport);
	if(pseudoport == 0 ){
		//printf("warn: NAT64 table is full\n");
		return -2;	//NAT64 table is full
	}
	//p[12]=0x08; p[13]=0x00;		//type ipv4
	p[0]=0x45;					//ipv4, header len=20B
	p[1]=0x00;					//no services, framgentation etc
	uint16_t tot_len = l+20;
	p[2]=(tot_len&0xff00)>>8; p[3]=tot_len&0xff;	//total len
	//printf("total len id %d\n",tot_len);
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
	/*printf("sending UDP packet, len %d\n",*len);
	for(uint16_t i=0; i<*len; i++){
		printf("%2d: %02x  ",i,p[i]);
		if(i%4==3 && i!=0)
			printf("\t");
		if(i%8==7 && i!=0)
			printf("\n");
	}*/
	//uint8_t mac1[]={0xc8,0xd3,0xff,0xcd,0x0f,0xb5};

	//memcpy(p,mac1,6);
	//memcpy(&p[6],mac1,4);
	return 0;
}

//create row if doesnt exist and returns pseudo port (0 in case of failure)
uint16_t nat64_create_row(uint32_t ipv4, uint8_t *ipv6, uint16_t portd4, uint16_t port6,uint8_t type){
	//check if row exist
	for(uint8_t i=0; i<NAT64_LIST_SIZE;i++){
		if(nat_list[i].ipv4==ipv4)
			if(portd4==nat_list[i].port4 && port6==nat_list[i].port6){
				if(memcmp(ipv6,nat_list[i].ipv6,16)==0){
					//printf("row already exists\n");
					//nat64_print_table();
					return(nat_list[i].pseudoport);	//in case it does, return pseudo port
				}
			}
	}

	//in case it doesnt, create row and return its pseudo port

	if(nat64_index>=NAT64_LIST_SIZE)
		return 0;		//too many rows
	memcpy(&nat_list[nat64_index].ipv4,&ipv4,4);
	memcpy(nat_list[nat64_index].ipv6,ipv6,16);
	nat_list[nat64_index].port4=portd4;
	nat_list[nat64_index].port6=port6;
	uint16_t pseudoport=START_PORT+nat64_index;	//todo generating pseudoport
	nat_list[nat64_index].pseudoport=pseudoport;
	nat_list[nat64_index].type=type;
	nat64_index++;
	printf("creating row; new table is:\n");
	nat64_print_table();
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








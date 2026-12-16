"""Exercise actual socket admission/connect/cleanup with deterministic socket IO."""
from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[2];source=(root/'main/spotting_service.c').read_text()
def fn(name):
 m=re.search(r'^static [^\n;{}]*\b'+name+r'\([^;{}]*?\)\s*\{',source,re.M);assert m,name
 i=source.index('{',m.start())+1;depth=1
 while depth:depth+=(source[i]=='{')-(source[i]=='}');i+=1
 return source[m.start():i]
pre=r'''
#include "spotting_parser.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <time.h>
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_8BIT 2
#define pdMS_TO_TICKS(x) (x)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
static uint32_t rx_total;static int last_receive_error,last_resolve_error,last_connect_error;
static int read_available,recv_result=3;static unsigned recv_calls;
static unsigned free_bytes=65536,largest=12288,connect_reason,parser_bad,closes,dns;
static bool lease,gate,logged,authenticated,auth_reported,fail_dns,fail_gate,timeout_connect,fail_socket;
static int connection=-1;
static uint32_t session;static uint64_t session_ms;static int64_t session_utc;
static sp_stream_t stream;
static size_t heap_caps_get_free_size(int caps){(void)caps;return free_bytes;}
static size_t heap_caps_get_largest_free_block(int caps){(void)caps;return largest;}
static uint64_t ms(void){return 1000;}
static bool network_gate_stream_claim(void){if(lease)return false;lease=true;return true;}
static void network_gate_stream_release(void){assert(lease);lease=false;}
static bool network_gate_acquire_named(const char *n,unsigned ticks){assert(!gate&&ticks==1000);(void)n;if(fail_gate)return false;gate=true;return true;}
static void network_gate_release(void){assert(gate);gate=false;}
static struct sockaddr address;
static struct addrinfo info={.ai_family=AF_INET,.ai_socktype=SOCK_STREAM,.ai_addr=&address,.ai_addrlen=sizeof(address)};
static int fake_dns(const char *host,const char *port,const struct addrinfo *h,struct addrinfo **out){(void)host;(void)port;(void)h;assert(!gate&&lease);dns++;*out=fail_dns?NULL:&info;return fail_dns?EAI_AGAIN:0;}
static void fake_free(struct addrinfo *a){assert(a==&info);}
static int fake_socket(int a,int b,int c){(void)a;(void)b;(void)c;assert(gate);if(fail_socket){errno=EMFILE;return -1;}return 11;}
static int fake_fcntl(int fd,int cmd,int value){assert(fd==11&&cmd==F_SETFL&&value==O_NONBLOCK);return 0;}
static int fake_setopt(int fd,int level,int option,const void *v,socklen_t size){(void)fd;(void)level;(void)option;(void)v;(void)size;return 0;}
static int fake_connect(int fd,const struct sockaddr *a,socklen_t size){(void)fd;(void)a;(void)size;assert(gate);errno=EINPROGRESS;return -1;}
static int fake_select(int n,fd_set *r,fd_set *w,fd_set *e,struct timeval *t){(void)n;(void)r;(void)w;(void)e;if(r){assert(!w&&!e&&t->tv_sec==0&&t->tv_usec==0);return read_available;}assert(gate&&t->tv_sec==2);return timeout_connect?0:1;}
static int fake_getopt(int fd,int l,int o,void *v,socklen_t *size){(void)fd;(void)l;(void)o;(void)size;*(int*)v=0;return 0;}
static int fake_close(int fd){assert(fd==11);closes++;return 0;}
static int fake_recv(int fd,void *p,size_t n,int flags){assert(fd==11&&n>=3&&!flags);recv_calls++;if(recv_result>0)memcpy(p,"abc",3);return recv_result;}
#define recv fake_recv
#define getaddrinfo fake_dns
#define freeaddrinfo fake_free
#define socket fake_socket
#define fcntl fake_fcntl
#define setsockopt fake_setopt
#define connect fake_connect
#define select fake_select
#define getsockopt fake_getopt
#define close fake_close
'''
body=r'''
int main(void){assert(!login_expired(65000,68727));assert(!login_expired(68727,68727));assert(!login_expired(88727,68727));assert(login_expired(88728,68727));sp_config_t c={.host="fixture.test",.port=7300};free_bytes=65535;assert(!connect_socket(&c)&&connect_reason==1&&!lease&&!gate&&!dns);free_bytes=65536;largest=12287;assert(!connect_socket(&c)&&connect_reason==1&&!dns);largest=12288;fail_socket=true;assert(!connect_socket(&c)&&connect_reason==5&&last_connect_error==EMFILE&&!lease&&!gate);fail_socket=false;dns=0;assert(connect_socket(&c)&&connection==11&&lease&&!gate&&dns==1&&session==1);uint8_t input[12];assert(read_cluster(input,sizeof(input))==-2&&!recv_calls);read_available=1;assert(read_cluster(input,sizeof(input))==3&&recv_calls==1&&!memcmp(input,"abc",3));recv_result=0;assert(read_cluster(input,sizeof(input))==0&&recv_calls==2);read_available=-1;errno=EINTR;assert(read_cluster(input,sizeof(input))==-2);errno=EBADF;assert(read_cluster(input,sizeof(input))==-1);logged=authenticated=auth_reported=true;close_socket();assert(!lease&&!gate&&connection==-1&&!logged&&!authenticated&&!auth_reported&&closes==1);fail_dns=true;assert(!connect_socket(&c)&&connect_reason==4&&last_resolve_error==EAI_AGAIN&&!lease&&!gate);fail_dns=false;fail_gate=true;assert(!connect_socket(&c)&&connect_reason==3&&!lease&&!gate);fail_gate=false;timeout_connect=true;assert(!connect_socket(&c)&&connect_reason==6&&last_connect_error==ETIMEDOUT&&!lease&&!gate&&connection==-1&&closes==2);puts("Spotting socket PASS: actual 64 KiB/12 KiB admission boundaries, DNS outside ordinary gate, nonblocking connect/two-second bound, one persistent lease with released gate, DNS/gate/TCP failure cleanup and close/reset.");}
'''
out=root/'build/spotting/socket-test.c';out.write_text(pre+fn('close_socket')+fn('connect_socket')+fn('read_cluster')+fn('login_expired')+body);binary=out.with_suffix('');subprocess.run(['cc','-std=c11','-D_GNU_SOURCE','-fsanitize=address,undefined','-I',str(root/'main'),str(out),'-o',str(binary)],check=True);subprocess.run([str(binary)],check=True)

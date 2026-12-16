"""Independent Python SRP/Cognito proof vs the actual C client using OpenSSL.
No real credentials or online sign-ins are used by this test.
"""
from pathlib import Path
import subprocess,tempfile,hashlib,hmac,base64,re
root=Path(__file__).resolve().parents[2]
source=(root/'main/pota_srp.c').read_text();section=source[source.index('static const char N_HEX[]'):];section=section[:section.index(';')];N=int(''.join(re.findall(r'"([A-F0-9]+)"',section)),16)
def pad(x):
 b=x.to_bytes(max(1,(x.bit_length()+7)//8),'big');return b'\0'+b if b[0]&128 else b
H=lambda b:hashlib.sha256(b).digest()
random=bytes(range(1,129));a=int.from_bytes(random,'big');A=pow(2,a,N);k=int.from_bytes(H(pad(N)+pad(2)),'big')
salt=int('f1a23456789abcdef0011223344556677',16);pool='nA5jZ0klh';user='test-canonical-user';password='Test-only-Passw0rd!';stamp='Tue Nov 24 9:08:07 UTC 2026';block=base64.b64encode(bytes(i % 256 for i in range(1929))).decode()
assert len(block)==2572  # Observed POTA Cognito challenge size; fake contents only.
x=int.from_bytes(H(pad(salt)+H((pool+user+':'+password).encode())),'big');b=12345678901234567890123456789;B=(k*pow(2,x,N)+pow(2,b,N))%N;u=int.from_bytes(H(pad(A)+pad(B)),'big');S=pow((B-k*pow(2,x,N))%N,a+u*x,N)
prk=hmac.new(pad(u),pad(S),hashlib.sha256).digest();key=hmac.new(prk,b'Caldera Derived Key\x01',hashlib.sha256).digest()[:16]
proof=base64.b64encode(hmac.new(key,(pool+user).encode()+base64.b64decode(block)+stamp.encode(),hashlib.sha256).digest()).decode()
dv_secret=base64.b64encode(bytes(range(40))).decode();dv_salt=bytes(range(240,256));dv_group='test-device-group';dv_key='us-east-2_00000000-0000-0000-0000-000000000000'
dv_x=int.from_bytes(H(pad(int.from_bytes(dv_salt,'big'))+H((dv_group+dv_key+':'+dv_secret).encode())),'big')
dv_salt64=base64.b64encode(pad(int.from_bytes(dv_salt,'big'))).decode();dv_verifier64=base64.b64encode(pad(pow(2,dv_x,N))).decode()
c=f'''#include "pota_srp.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){{unsigned char random[128];for(unsigned i=0;i<128;i++)random[i]=i+1;char a[257],A[769],proof[45];assert(pota_srp_start(random,a,A));pota_srp_failure_t failure;assert(pota_srp_self_test(&failure));puts(A);assert(pota_srp_proof(a,A,"{pool}","{user}","{password}","{B:x}","{salt:x}","{block}","{stamp}",proof));puts(proof);
assert(pota_srp_proof_ex(a,A,"{pool}","{user}","{password}","00{B:x}","{salt:x}","{block}","{stamp}",proof,&failure));
assert(!pota_srp_proof_ex(a,A,"{pool}","{user}","{password}","0","{salt:x}","{block}","{stamp}",proof,&failure));
assert(strcmp(failure.stage,"nonzero server value")==0);
assert(!pota_srp_proof(a,A,"{pool}","{user}","{password}","{N:x}","{salt:x}","{block}","{stamp}",proof));
assert(!pota_srp_proof(a,A,"{pool}","{user}","{password}","{B:x}","not-hex","{block}","{stamp}",proof));
char oversized[4101];memset(oversized,'A',sizeof(oversized)-1);oversized[sizeof(oversized)-1]=0;
assert(!pota_srp_proof_ex(a,A,"{pool}","{user}","{password}","{B:x}","{salt:x}",oversized,"{stamp}",proof,&failure));
assert(strcmp(failure.stage,"text bounds")==0);
unsigned char dr[40],ds[16];for(unsigned i=0;i<40;i++)dr[i]=i;for(unsigned i=0;i<16;i++)ds[i]=240+i;char salt64[25],verifier64[517];
assert(pota_srp_device_verifier("{dv_group}","{dv_key}",dr,ds,salt64,verifier64));assert(!strcmp(salt64,"{dv_salt64}"));assert(!strcmp(verifier64,"{dv_verifier64}"));
unsigned char z[128]={{0}};assert(!pota_srp_start(z,a,A));}}
'''
with tempfile.TemporaryDirectory(prefix='pota-srp-') as tmp:
 p=Path(tmp);(p/'test.c').write_text(c)
 subprocess.run(['cc','-std=c11','-Wno-deprecated-declarations','-fsanitize=address,undefined','-g','-I'+str(root/'main'),'-I/opt/homebrew/opt/openssl@3/include',str(p/'test.c'),str(root/'main/pota_srp.c'),'-L/opt/homebrew/opt/openssl@3/lib','-lcrypto','-o',str(p/'test')],check=True)
 result=subprocess.run([str(p/'test')],text=True,capture_output=True,check=True).stdout.splitlines()
 assert int(result[0],16)==A and result[1]==proof,(result,proof)
print('PASS: independent Cognito SRP-6a A/shared-key/HKDF/HMAC proof, device registration known answer, 2572-byte provider block, oversized block rejection, high-bit salt padding, zero A/B rejection, B mod N rejection, invalid hex; ASan/UBSan')

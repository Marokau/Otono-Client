#include "V95Codec.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace archive::v95 { namespace {
using Byte = std::uint8_t;
constexpr std::uint16_t Version = 95;
constexpr std::array<Byte, 32> AesKey{0x13,0,0,0,8,0,0,0,6,0,0,0,0xB4,0,0,0,0x1B,0,0,0,0x0F,0,0,0,0x33,0,0,0,0x52,0,0,0};
constexpr char ShuffleHex[] =
"EC3F77A445D071BFB79820FC4BE9B3E15C22F70C441B81BD638DD4C3F21019E0"
"FBA16E66EAAED6CE06184EEB7895DBBAB6427A2A830B54676DE865E72F07F3AA"
"277B85B026FD8BA9FABEA8D7CBCC92DAF993602DDDD2A29B395F82214C69F831"
"87EE8EAD8C6ABCB56B5913F10400F65A3579488F15CD9757123E37FF9D4F51F5"
"A370BB1475C2B872C0ED7D68C92E0D624617114D6CC47E53C125C79A1C88582C"
"89DC026440015D38A5E2AF55D5EF1A7CA75BA66F869F73E60ADE2B994A479CDF"
"09769E300EE4B294A03B341D280F36E323B403D890C83CFE5E3224501F3A438A"
"964174AC5233F0D92980B116D3AB91B9847F611ECFC5D1563DCAF405C6E50849";

constexpr Byte hexDigit(char c) { return c >= 'A' ? Byte(c - 'A' + 10) : Byte(c - '0'); }
constexpr auto shuffle() { std::array<Byte,256> a{}; for(std::size_t i=0;i<a.size();++i)a[i]=Byte(hexDigit(ShuffleHex[i*2])<<4|hexDigit(ShuffleHex[i*2+1])); return a; }
constexpr auto Shuffle=shuffle();
constexpr Byte rotl(Byte x,unsigned n){n%=8;return Byte((unsigned(x)<<n)|(unsigned(x)>>(8-n)%8));}
constexpr Byte rotr(Byte x,unsigned n){n%=8;return Byte((unsigned(x)>>n)|(unsigned(x)<<(8-n)%8));}
constexpr Byte xtime(Byte x){return Byte((x<<1)^((x&0x80)?0x1B:0));}
constexpr Byte multiply(Byte a,Byte b){Byte r=0;while(b){if(b&1)r^=a;a=xtime(a);b>>=1;}return r;}
constexpr Byte inverse(Byte x){if(!x)return 0;Byte r=1,b=x;unsigned p=254;while(p){if(p&1)r=multiply(r,b);b=multiply(b,b);p>>=1;}return r;}
constexpr Byte sbox(Byte x){Byte y=inverse(x);return Byte(y^rotl(y,1)^rotl(y,2)^rotl(y,3)^rotl(y,4)^0x63);}

class Aes256 {
public:
 Aes256(){std::copy(AesKey.begin(),AesKey.end(),keys.begin());Byte rc=1;for(std::size_t n=32;n<keys.size();n+=4){std::array<Byte,4> t{keys[n-4],keys[n-3],keys[n-2],keys[n-1]};if(n%32==0){std::rotate(t.begin(),t.begin()+1,t.end());for(auto&v:t)v=sbox(v);t[0]^=rc;rc=xtime(rc);}else if(n%32==16)for(auto&v:t)v=sbox(v);for(int j=0;j<4;++j)keys[n+j]=Byte(keys[n-32+j]^t[j]);}}
 void encrypt(std::array<Byte,16>& s)const{add(s,0);for(int round=1;round<14;++round){sub(s);shift(s);mix(s);add(s,round);}sub(s);shift(s);add(s,14);}
private:
 std::array<Byte,240> keys{};
 void add(std::array<Byte,16>&s,int r)const{for(int i=0;i<16;++i)s[i]^=keys[r*16+i];}
 static void sub(std::array<Byte,16>&s){for(auto&v:s)v=sbox(v);}
 static void shift(std::array<Byte,16>&s){auto a=s;for(int r=0;r<4;++r)for(int c=0;c<4;++c)s[r+4*c]=a[r+4*((c+r)%4)];}
 static void mix(std::array<Byte,16>&s){for(int c=0;c<4;++c){Byte*a=&s[c*4];Byte x=Byte(a[0]^a[1]^a[2]^a[3]),u=a[0];a[0]^=x^xtime(Byte(a[0]^a[1]));a[1]^=x^xtime(Byte(a[1]^a[2]));a[2]^=x^xtime(Byte(a[2]^a[3]));a[3]^=x^xtime(Byte(a[3]^u));}}
};

void aesCrypt(std::vector<Byte>& data,const std::array<Byte,4>&iv){static const Aes256 aes;std::size_t at=0,segment=0x5B0;while(at<data.size()){auto count=std::min(segment,data.size()-at);std::array<Byte,16> block{};for(std::size_t i=0;i<16;++i)block[i]=iv[i%4];for(std::size_t i=0;i<count;++i){if(i%16==0)aes.encrypt(block);data[at+i]^=block[i%16];}at+=count;segment=0x5B4;}}
void shandaEncrypt(std::vector<Byte>&d){for(int pass=0;pass<3;++pass){int a=int(d.size());Byte b=0;for(auto&v:d){b^=Byte(a+rotl(v,3));v=Byte(0x47-rotr(b,unsigned(a)));--a;}a=int(d.size());b=0;for(auto i=d.rbegin();i!=d.rend();++i){b^=Byte(a+rotl(*i,4));*i=rotr(Byte(b^0x13),3);--a;}}}
void shandaDecrypt(std::vector<Byte>&d){for(int pass=0;pass<3;++pass){int a=int(d.size());Byte b=0;for(auto i=d.rbegin();i!=d.rend();++i){Byte c=Byte(rotl(*i,3)^0x13);*i=rotr(Byte((b^c)-a),4);b=c;--a;}a=int(d.size());b=0;for(auto&v:d){Byte c=rotl(Byte(~Byte(v-0x48)),unsigned(a));v=rotr(Byte((b^c)-a),3);b=c;--a;}}}
void advance(std::array<Byte,4>&iv){std::array<std::uint32_t,4> k{0xF2,0x53,0x50,0xC6};for(Byte v:iv){k[0]+=Shuffle[k[1]&255]-v;k[1]-=k[2]^Shuffle[v];k[2]^=Shuffle[k[3]&255]+v;k[3]-=k[0]-Shuffle[v];std::uint32_t b=(k[0]&255)|((k[1]&255)<<8)|((k[2]&255)<<16)|((k[3]&255)<<24);b=(b<<3)|(b>>29);for(int i=0;i<4;++i)k[i]=(b>>(i*8))&255;}for(int i=0;i<4;++i)iv[i]=Byte(k[i]);}
std::uint16_t le16(std::span<const Byte>s,std::size_t p=0){return std::uint16_t(s[p]|std::uint16_t(s[p+1])<<8);}
std::vector<Byte> encode(std::span<const Byte>p,std::array<Byte,4>&iv,bool client){if(p.size()>std::numeric_limits<std::uint16_t>::max())throw std::length_error("v95 packet exceeds 65535 bytes");std::uint16_t version=client?Version:std::uint16_t(0xFFFF-Version),seq=std::uint16_t((iv[2]|iv[3]<<8)^version),len=std::uint16_t(p.size())^seq;std::vector<Byte> out{Byte(seq),Byte(seq>>8),Byte(len),Byte(len>>8)};std::vector<Byte>d(p.begin(),p.end());shandaEncrypt(d);aesCrypt(d,iv);advance(iv);out.insert(out.end(),d.begin(),d.end());return out;}
std::vector<Byte> decode(std::span<const Byte>f,std::array<Byte,4>&iv,bool client){if(f.size()<4)throw std::invalid_argument("truncated v95 header");auto seq=le16(f),expected=std::uint16_t((iv[2]|iv[3]<<8)^(client?Version:std::uint16_t(0xFFFF-Version)));if(seq!=expected)throw std::invalid_argument("invalid v95 cipher sequence");auto len=std::uint16_t(seq^le16(f,2));if(f.size()!=std::size_t(len)+4)throw std::invalid_argument("invalid v95 frame length");std::vector<Byte>d(f.begin()+4,f.end());aesCrypt(d,iv);shandaDecrypt(d);advance(iv);return d;}
}

Handshake parseHandshake(std::span<const Byte>f){if(f.size()<2)throw std::invalid_argument("truncated handshake");auto n=le16(f);if(f.size()!=std::size_t(n)+2||n<13)throw std::invalid_argument("invalid handshake length");Handshake h;std::size_t p=2;h.version=le16(f,p);p+=2;auto patch=le16(f,p);p+=2;if(p+patch+9!=f.size())throw std::invalid_argument("invalid handshake payload");h.patch.assign(reinterpret_cast<const char*>(f.data()+p),patch);p+=patch;std::copy_n(f.begin()+p,4,h.clientSendIv.begin());p+=4;std::copy_n(f.begin()+p,4,h.clientReceiveIv.begin());p+=4;h.locale=f[p];return h;}
std::vector<Byte> encodeClient(std::span<const Byte>p,std::array<Byte,4>&iv){return encode(p,iv,true);}
std::vector<Byte> encodeServer(std::span<const Byte>p,std::array<Byte,4>&iv){return encode(p,iv,false);}
std::vector<Byte> decodeClient(std::span<const Byte>f,std::array<Byte,4>&iv){return decode(f,iv,true);}
std::vector<Byte> decodeServer(std::span<const Byte>f,std::array<Byte,4>&iv){return decode(f,iv,false);}
StreamDecoder::StreamDecoder(bool fromServer,std::array<Byte,4> iv):fromServer_(fromServer),iv_(iv){}
std::vector<std::vector<Byte>> StreamDecoder::feed(std::span<const Byte> bytes){
 buffered_.insert(buffered_.end(),bytes.begin(),bytes.end());std::vector<std::vector<Byte>> packets;
 while(buffered_.size()>=4){auto header=std::span<const Byte>(buffered_.data(),4);auto seq=le16(header);auto expected=std::uint16_t((iv_[2]|iv_[3]<<8)^(fromServer_?std::uint16_t(0xFFFF-Version):Version));if(seq!=expected)throw std::invalid_argument("invalid v95 stream sequence");auto length=std::uint16_t(seq^le16(header,2));if(buffered_.size()<std::size_t(length)+4)break;auto frame=std::span<const Byte>(buffered_.data(),std::size_t(length)+4);packets.push_back(fromServer_?decodeServer(frame,iv_):decodeClient(frame,iv_));buffered_.erase(buffered_.begin(),buffered_.begin()+std::ptrdiff_t(length+4));
 }return packets;
}
}

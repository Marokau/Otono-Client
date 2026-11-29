#include "net/V95Session.hpp"
#include <iostream>
#include <stdexcept>

namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
}

int main(int argc,char**argv)try{
    if(argc!=2)throw std::runtime_error("loopback port required");
    archive::v95::Session session("127.0.0.1",static_cast<std::uint16_t>(std::stoi(argv[1])));
    auto& handshake=session.handshake();require(handshake.version==95&&handshake.patch=="1"&&handshake.locale==8,"Java handshake metadata changed");

    const std::vector<std::uint8_t> request{0x01,0x00,0x2A,0x00,0x00,0x00};
    session.send(request);require(session.receive()==std::vector<std::uint8_t>({0x00,0x00,0x2A,0x00,0x00,0x00}),"Java response plaintext changed");session.close();
    std::cout<<"PASS C++/Java handshake and encrypted packet exchange\n";return 0;
}catch(const std::exception& exception){std::cerr<<exception.what()<<'\n';return 1;}

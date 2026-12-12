#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "protocolCraft/BasePacket.hpp"

namespace ProtocolCraft
{
    class ClientboundKeyPacket : public BasePacket<ClientboundKeyPacket>
    {
    public:
        static constexpr std::string_view packet_name = "Key";

        SERIALIZED_FIELD(Salt, unsigned long long int);
        SERIALIZED_FIELD(ServerId, std::string);
        SERIALIZED_FIELD(ServerKey, std::vector<unsigned char>);
        SERIALIZED_FIELD(ShouldAuthenticate, bool);

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

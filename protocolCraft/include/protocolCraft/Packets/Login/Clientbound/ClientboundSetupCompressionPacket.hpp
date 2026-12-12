#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "protocolCraft/BasePacket.hpp"

namespace ProtocolCraft
{
    class ClientboundSetupCompressionPacket : public BasePacket<ClientboundSetupCompressionPacket>
    {
    public:
        static constexpr std::string_view packet_name = "Setup Compression";

        SERIALIZED_FIELD(CompressionThreshold, VarInt);

        DECLARE_READ_WRITE_SERIALIZE;
    };
} //ProtocolCraft
#endif

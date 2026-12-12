#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "protocolCraft/BasePacket.hpp"

namespace ProtocolCraft
{
    class ClientboundApplyOptionsPacket : public BasePacket<ClientboundApplyOptionsPacket>
    {
    public:
        static constexpr std::string_view packet_name = "Apply Options";

        SERIALIZED_FIELD(Options, unsigned char);

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

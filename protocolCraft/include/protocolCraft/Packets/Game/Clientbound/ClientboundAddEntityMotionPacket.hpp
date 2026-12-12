#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "protocolCraft/BasePacket.hpp"
#include "protocolCraft/Types/LpVec3.hpp"

namespace ProtocolCraft
{
    class ClientboundAddEntityMotionPacket : public BasePacket<ClientboundAddEntityMotionPacket>
    {
    public:
        static constexpr std::string_view packet_name = "Add Entity Motion";

        SERIALIZED_FIELD(EntityId, VarInt);
        SERIALIZED_FIELD(Impulse, LpVec3);

        DECLARE_READ_WRITE_SERIALIZE;
    };
} //ProtocolCraft
#endif

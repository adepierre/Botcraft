#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "protocolCraft/BasePacket.hpp"

namespace ProtocolCraft
{
    class ServerboundOptionsAppliedPacket : public BasePacket<ServerboundOptionsAppliedPacket>
    {
    public:
        static constexpr std::string_view packet_name = "Options Applied";

        DECLARE_READ_WRITE_SERIALIZE;
    };
} // ProtocolCraft
#endif

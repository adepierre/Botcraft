#if PROTOCOL_VERSION > 765 /* > 1.20.4 */
#pragma once

#include "protocolCraft/BasePacket.hpp"

#if PROTOCOL_VERSION > 777 /* > 26.3 */
#include <map>
#endif
#include <string>

namespace ProtocolCraft
{
    class ClientboundTransferConfigurationPacket : public BasePacket<ClientboundTransferConfigurationPacket>
    {
    public:
        static constexpr std::string_view packet_name = "Transfer (Configuration)";

        SERIALIZED_FIELD(Host, std::string);
        SERIALIZED_FIELD(Port, VarInt);
#if PROTOCOL_VERSION > 777 /* > 26.3 */
        SERIALIZED_FIELD(Properties, std::map<std::string, std::string>);
#endif

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

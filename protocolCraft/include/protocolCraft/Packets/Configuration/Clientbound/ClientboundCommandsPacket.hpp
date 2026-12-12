#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "protocolCraft/BasePacket.hpp"
#include "protocolCraft/Types/CommandNode/CommandNode.hpp"

namespace ProtocolCraft
{
    class ClientboundCommandsConfigurationPacket : public BasePacket<ClientboundCommandsConfigurationPacket>
    {
    public:
        static constexpr std::string_view packet_name = "Commands (Configuration)";

        SERIALIZED_FIELD(Nodes, std::vector<CommandNode>);
        SERIALIZED_FIELD(RootIndex, VarInt);

        DECLARE_READ_WRITE_SERIALIZE;
    };
} //ProtocolCraft
#endif

#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "protocolCraft/Types/CommandNode/BrigadierProperty.hpp"

namespace ProtocolCraft
{
    class BrigadierPropertyContext : public BrigadierProperty
    {
        SERIALIZED_FIELD(Type, VarInt);

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

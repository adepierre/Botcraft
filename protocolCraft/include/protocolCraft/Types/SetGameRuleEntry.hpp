#if PROTOCOL_VERSION > 774 /* > 1.21.11 */
#pragma once

#include "protocolCraft/NetworkType.hpp"
#if PROTOCOL_VERSION < 779 /* < 26.4.1 */
#include "protocolCraft/Types/Identifier.hpp"
#endif

#include <string>

namespace ProtocolCraft
{
    class SetGameRuleEntry : public NetworkType
    {
#if PROTOCOL_VERSION < 779 /* < 26.4.1 */
        SERIALIZED_FIELD(GameRuleKey, Identifier);
#else
        SERIALIZED_FIELD(GameRule, VarInt);
#endif
        SERIALIZED_FIELD(Value, std::string);

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

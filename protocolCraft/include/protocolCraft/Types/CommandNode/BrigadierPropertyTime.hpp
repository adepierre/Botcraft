#if PROTOCOL_VERSION > 761 /* > 1.19.3 */
#pragma once

#include "protocolCraft/Types/CommandNode/BrigadierProperty.hpp"

namespace ProtocolCraft
{
    class BrigadierPropertyTime : public BrigadierProperty
    {
#if PROTOCOL_VERSION < 778 /* < 26.4 */
        SERIALIZED_FIELD(Min, int);
#else
        DEFINE_CONDITION(Flags1, GetFlags() & 0x01);
        DEFINE_CONDITION(Flags2, GetFlags() & 0x02);

        SERIALIZED_FIELD(Flags, char);
        SERIALIZED_FIELD(Min, Internal::Conditioned<int, &BrigadierPropertyTime::Flags1>);
        SERIALIZED_FIELD(Max, Internal::Conditioned<int, &BrigadierPropertyTime::Flags2>);
#endif

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

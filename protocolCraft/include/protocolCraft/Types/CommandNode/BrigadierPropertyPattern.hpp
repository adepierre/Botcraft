#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "protocolCraft/Types/CommandNode/BrigadierProperty.hpp"
#include "protocolCraft/Types/Chat/Chat.hpp"

#include <string>
#include <optional>

namespace ProtocolCraft
{
    class BrigadierPropertyPattern : public BrigadierProperty
    {
        SERIALIZED_FIELD(Pattern, std::string);
        SERIALIZED_FIELD(ErrorMessage, std::optional<Chat>);

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

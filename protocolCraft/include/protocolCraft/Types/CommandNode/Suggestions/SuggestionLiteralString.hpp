#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once
#include "protocolCraft/Types/CommandNode/Suggestions/SerializableSuggestionData.hpp"

#include <string>
#include <vector>

namespace ProtocolCraft
{
    class SuggestionLiteralString : public SerializableSuggestionData
    {
        SERIALIZED_FIELD(Values, std::vector<std::string>);

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

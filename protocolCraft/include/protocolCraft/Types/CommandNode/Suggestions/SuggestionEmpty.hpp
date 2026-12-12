#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once
#include "protocolCraft/Types/CommandNode/Suggestions/SerializableSuggestionData.hpp"

namespace ProtocolCraft
{
    class SuggestionEmpty : public SerializableSuggestionData
    {
        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

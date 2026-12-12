#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once
#include "protocolCraft/NetworkType.hpp"

namespace ProtocolCraft
{
    class SerializableSuggestionData : public NetworkType
    {
    public:
        virtual ~SerializableSuggestionData() {};
    };
}
#endif

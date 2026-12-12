#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once
#include "protocolCraft/NetworkType.hpp"
#include "protocolCraft/Utilities/DynamicType.hpp"

#include <memory>

namespace ProtocolCraft
{
    enum class SerializableSuggestionDataType
    {
        None = -1,
        AskServer,
        AvailableSounds,
        SummonableEntities,
        PostEffects,
        Literal,
        NUM_SERIALIZABLE_SUGGESTION_DATA_TYPES
    };

    class SerializableSuggestionData;

    class SerializableSuggestion : public NetworkType
    {
    private:
        static std::shared_ptr<SerializableSuggestionData> CreateSerializableSuggestionData(const SerializableSuggestionDataType type);

        SERIALIZED_DYNAMIC_FIELD(SerializableSuggestion, Type, Data, SerializableSuggestionData, SerializableSuggestion::CreateSerializableSuggestionData, Internal::DiffType<SerializableSuggestionDataType, VarInt>);

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

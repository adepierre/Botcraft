#if PROTOCOL_VERSION > 777 /* > 26.3 */
#include "protocolCraft/Types/CommandNode/Suggestions/SerializableSuggestion.hpp"

#include "protocolCraft/Types/CommandNode/Suggestions/SuggestionEmpty.hpp"
#include "protocolCraft/Types/CommandNode/Suggestions/SuggestionLiteralString.hpp"

namespace ProtocolCraft
{
    DEFINE_NETWORK_TYPE(SuggestionEmpty);
    DEFINE_NETWORK_TYPE(SuggestionLiteralString);

    std::shared_ptr<SerializableSuggestionData> SerializableSuggestion::CreateSerializableSuggestionData(const SerializableSuggestionDataType type)
    {
        switch (type)
        {
        case SerializableSuggestionDataType::AskServer:
        case SerializableSuggestionDataType::AvailableSounds:
        case SerializableSuggestionDataType::SummonableEntities:
        case SerializableSuggestionDataType::PostEffects:
            return std::make_shared<SuggestionEmpty>();
        case SerializableSuggestionDataType::Literal:
            return std::make_shared<SuggestionLiteralString>();
        default:
            // This should not happen
            throw std::runtime_error("Unable to create SerializableSuggestionData with id: " + std::to_string(static_cast<int>(type)) + ".");
            return nullptr;
        }
    }

    DEFINE_NETWORK_TYPE(SerializableSuggestion);
}
#endif

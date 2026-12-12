#if PROTOCOL_VERSION > 767 /* > 1.21.1 */
#pragma once
#include "protocolCraft/Types/Components/DataComponentType.hpp"
#include "protocolCraft/Types/Holder.hpp"
#include "protocolCraft/Types/Sound/SoundEvent.hpp"
#include "protocolCraft/Types/Components/Subtypes/ConsumeEffects/ConsumeEffect.hpp"

#if PROTOCOL_VERSION > 777 /* > 26.3 */
#include <optional>
#endif

namespace ProtocolCraft
{
    namespace Components
    {
        class DataComponentTypeConsumable : public DataComponentType
        {
            SERIALIZED_FIELD(ConsumeSeconds, float);
            SERIALIZED_FIELD(Animation, VarInt);
#if PROTOCOL_VERSION < 778 /* < 26.4 */
            SERIALIZED_FIELD(Sound, Holder<SoundEvent>);
#else
            SERIALIZED_FIELD(Sound, std::optional<Holder<SoundEvent>>);
#endif
            SERIALIZED_FIELD(HasConsumeParticles, bool);
            SERIALIZED_FIELD(OnConsumeEffects, std::vector<ConsumeEffect>);

            DECLARE_READ_WRITE_SERIALIZE;
        };
    }
}
#endif

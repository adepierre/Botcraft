#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "protocolCraft/Types/Particles/ParticleOption.hpp"

namespace ProtocolCraft
{
    class BubbleColumnUpParticleOption : public ParticleOption
    {
        SERIALIZED_FIELD(PopChance, float);

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

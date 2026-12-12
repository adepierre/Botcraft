#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "protocolCraft/Types/Particles/ParticleOption.hpp"

namespace ProtocolCraft
{
    class WaterCurrentDownParticleOption : public ParticleOption
    {
        SERIALIZED_FIELD(Radius, float);

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif

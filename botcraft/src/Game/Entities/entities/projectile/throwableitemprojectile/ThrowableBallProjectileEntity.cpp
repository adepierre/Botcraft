#if PROTOCOL_VERSION > 777 /* > 26.3 */
#include "botcraft/Game/Entities/entities/projectile/throwableitemprojectile/ThrowableBallProjectileEntity.hpp"

namespace Botcraft
{
    ThrowableBallProjectileEntity::ThrowableBallProjectileEntity()
    {

    }

    ThrowableBallProjectileEntity::~ThrowableBallProjectileEntity()
    {

    }

    bool ThrowableBallProjectileEntity::IsThrowableBallProjectile() const
    {
        return true;
    }

}
#endif

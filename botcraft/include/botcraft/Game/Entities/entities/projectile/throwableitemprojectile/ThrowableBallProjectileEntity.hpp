#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "botcraft/Game/Entities/entities/projectile/throwableitemprojectile/ThrowableItemProjectileEntity.hpp"


namespace Botcraft
{
    class ThrowableBallProjectileEntity : public ThrowableItemProjectileEntity
    {
    protected:
        static constexpr int metadata_count = 0;
        static constexpr int hierarchy_metadata_count = ThrowableItemProjectileEntity::metadata_count + ThrowableItemProjectileEntity::hierarchy_metadata_count;


    public:
        ThrowableBallProjectileEntity();
        virtual ~ThrowableBallProjectileEntity();

        virtual bool IsThrowableBallProjectile() const override;
    };
}
#endif

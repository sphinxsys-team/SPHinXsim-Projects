#ifndef AIR_EXPOSURE_CK_HPP
#define AIR_EXPOSURE_CK_HPP

#include "base_fluid_dynamics.h"
#include "interaction_ck.hpp"
#include "base_body_part.h"
#include <stdexcept>

namespace SPH
{
namespace fluid_dynamics
{
//=================================================================================================//
template <typename...>
class AirExposureCK;

template <typename... Parameters>
class AirExposureCK<Contact<Parameters...>>
    : public Interaction<Contact<Parameters...>>
{
    using BaseDynamicsType = Interaction<Contact<Parameters...>>;

  public:
    explicit AirExposureCK(Contact<Parameters...> &fluid_air_relation)
        : BaseDynamicsType(fluid_air_relation),
          dv_air_contact_(
              this->particles_->template registerStateVariable<int>(
                  "AirContact", 0)),
          dv_air_exposure_time_(
              this->particles_->template registerStateVariable<Real>(
                  "AirExposureTime", Real(0.0)))
    {
        this->particles_->template addEvolvingVariable<int>("AirContact");
        this->particles_->template addEvolvingVariable<Real>("AirExposureTime");

        this->particles_->template addVariableToWrite<int>("AirContact");
        this->particles_->template addVariableToWrite<Real>("AirExposureTime");
    }

    virtual ~AirExposureCK() = default;

    class InteractKernel : public BaseDynamicsType::InteractKernel
    {
      public:
        template <class ExecutionPolicy, class EncloserType>
        InteractKernel(const ExecutionPolicy &ex_policy, EncloserType &encloser)
        : BaseDynamicsType::InteractKernel(ex_policy, encloser),
        air_contact_(encloser.dv_air_contact_->DelegatedData(ex_policy)),
        air_exposure_time_(encloser.dv_air_exposure_time_->DelegatedData(ex_policy))
        {
            // Get emitter oriented box
            for (auto *part :
                 encloser.getBaseParticles().getBodyPartsByParticle())
            {
                if (auto *box = dynamic_cast<OrientedBoxByParticle *>(part))
                {
                    if (emitter_)
                        throw std::runtime_error("Multiple particle-based boxes.");

                    emitter_ = box->svOrientedBox()->DelegatedData(ex_policy);
                }
            }
        }

        void interact(size_t index_i, Real dt = 0.0)
        {
            if (this->hasNeighbor(index_i))
            {
                air_contact_[index_i] = 1;

                if (!emitter_ ||
                    !emitter_->checkContain(this->src_pos_[index_i]))
                {
                    air_exposure_time_[index_i] += dt;
                }
            }
            else
            {
                air_contact_[index_i] = 0;
            }
        }

      protected:
        int *air_contact_;
        Real *air_exposure_time_;
        OrientedBox *emitter_ = nullptr;
    };

  protected:
    DiscreteVariable<int> *dv_air_contact_;
    DiscreteVariable<Real> *dv_air_exposure_time_;
};
//=================================================================================================//
} // namespace fluid_dynamics
} // namespace SPH

#endif // AIR_EXPOSURE_CK_HPP
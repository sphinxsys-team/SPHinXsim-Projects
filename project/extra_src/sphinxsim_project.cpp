#include "sphinxsys.h"
#include "sphinxsim_project.h"
#include "riser_check.h"
#include "air_exposure_ck.hpp"
#include "sph_solver.h"
#include <nlohmann/json.hpp>

#include <iostream>
namespace SPH
{
//=================================================================================================//
void addExtraEndConditions(
    EntityManager &config_manager, SPHSystem &sph_system,
    StagePipeline<SimulationHookPoint> &simulation_pipeline, const json &config)
{
    const int extra_end_type = config.value("extra_end_type", 0);
    auto *extra_end_condition =sph_system.registerSystemVariable<int>(
            "ExtraEndCondition", 0);

    if (extra_end_type == 1)
    {
        auto &scaling_config = config_manager.getEntity<ScalingConfig>("ScalingConfig");
        const Real end_delay = scaling_config.jsonToReal(json(2.0), "Time");
        auto *sv_physical_time =&sph_system.svPhysicalTime();
        auto *sv_riser_top_time =sph_system.registerSystemVariable<Real>(
                "RisertopTriggertime", Real(-1.0));
        simulation_pipeline.insert_hook(
            SimulationHookPoint::AfterUpdateConfiguration,
            [extra_end_condition,
             sv_physical_time,
             sv_riser_top_time,
             end_delay]()
            {
                const Real current_time =sv_physical_time->getValue();
                const Real riser_top_time =sv_riser_top_time->getValue();

                if (!extra_end_condition->getValue() &&
                    riser_top_time >= Real(0.0) &&
                    current_time >= riser_top_time + end_delay)
                {
                    extra_end_condition->setValue(1);

                    std::cerr << "Extra end condition triggered."
                              << std::endl;
                }
            });
    }
}
//=================================================================================================//
bool addExtraMaterial(EntityManager &config_manager, SPHBody &sph_body,
                      const json &config, const std::string &type)
{
    return false;
}
//=================================================================================================//
void addExtraEmitterFeatures(
    EntityManager &config_manager, MainMethods &main_methods,
    FluidBody &fluid_body, FluidSolverConfig &fluid_solver_config,
    StagePipeline<SimulationHookPoint> &simulation_pipeline,
    const json &config)
{
    if (config.contains("riser_check"))
    {
        const json &riser_config = config.at("riser_check");
        auto &riser_fluid_height = addRiserCheck(config_manager, main_methods,fluid_body,config);
        auto &scaling_config = config_manager.getEntity<ScalingConfig>("ScalingConfig");
        auto *sv_physical_time = &fluid_body.getSPHSystem().svPhysicalTime();
        auto *sv_riser_lower_triggertime =fluid_body.getSPHSystem().registerSystemVariable<Real>(
                "RiserLowerTriggertime", -1.0);
        auto *sv_riser_top_time = fluid_body.getSPHSystem().registerSystemVariable<Real>(
                "RisertopTriggertime", -1.0);
        Real riser_top_height =scaling_config.jsonToReal(
                riser_config.at("riser_top_height"),
                "Length");
        Real riser_bottom_height = scaling_config.jsonToReal(
                riser_config.at("riser_bottom_height"),
                "Length");

        simulation_pipeline.insert_hook(
            SimulationHookPoint::AfterUpdateConfiguration,
            [&riser_fluid_height,
             &fluid_solver_config,
             sv_riser_lower_triggertime,
             sv_riser_top_time,
             sv_physical_time,
             riser_bottom_height,
             riser_top_height]()
            {
                Real current_height = riser_fluid_height.exec();
               
                if (sv_riser_lower_triggertime->getValue() < 0.0 &&
                    current_height >= riser_bottom_height)
                {
                    sv_riser_lower_triggertime->setValue(sv_physical_time->getValue());
                }
                if (sv_riser_top_time->getValue() < Real(0.0) &&
                    current_height >= riser_top_height)
                {
                    sv_riser_top_time->setValue(sv_physical_time->getValue());
                }
                if (fluid_solver_config.emitter_on_ &&
                    current_height >= riser_top_height)
                {
                    fluid_solver_config.emitter_on_ = false;

                    std::cerr << "Emitter stopped." << std::endl;
                }
            });
    }
}
//=================================================================================================//
void addExtraInflowSpeed(
    EntityManager &config_manager, MainMethods &main_methods, FluidBody &fluid_body,
    OrientedBoxByParticle &emitter, ParticleDynamicsGroup &inflow_condition,const json &config)
{
    const json &speed_config = config.at("casting_speed");
    auto &scaling_config = config_manager.getEntity<ScalingConfig>("ScalingConfig");
    Real normal_speed = scaling_config.jsonToReal(speed_config.at("normal_speed"), "Speed");
    Real triggered_speed = scaling_config.jsonToReal(speed_config.at("triggered_speed"), "Speed");
    Real deceleration_seconds =speed_config.value("deceleration_time", Real(0.5));
    Real deceleration_time = scaling_config.jsonToReal(json(deceleration_seconds), "Time");

    auto *sv_riser_lower_triggertime = fluid_body.getSPHSystem()
                                           .registerSystemVariable<Real>("RiserLowerTriggertime", -1.0);
    inflow_condition.add(&main_methods.template addStateDynamics<
                          fluid_dynamics::EmitterInflowConditionCK, CastingInflowSpeed>(
        emitter, normal_speed, triggered_speed, deceleration_time, sv_riser_lower_triggertime->Data()));
}
//=================================================================================================//
void addAirExposureIfPresent(
    SPHSystem &sph_system,SPHSolver &sph_solver,
    StagePipeline<InitializationHookPoint> &initialization_pipeline,
    StagePipeline<SimulationHookPoint> &simulation_pipeline,
    const json &config)
{
    const auto &fluid_bodies = config.at("fluid_bodies");

    if (fluid_bodies.size() != 2)
        return;

    std::string fluid_name;
    std::string air_name;

    for (const auto &body : fluid_bodies)
    {
        const std::string name = body.at("name").get<std::string>();

        if (name == "AirBody")
        {
            if (!body.value("air_oxidation", false))
                return;

            air_name = name;
        }
        else
        {
            fluid_name = name;
        }
    }

    if (fluid_name.empty() || air_name.empty())
        return;

    auto &fluid_air_relation = sph_system.getRelationByName<
        Contact<Relation<FluidBody, FluidBody>>>(fluid_name + air_name);

    auto &main_methods = sph_solver.getMainMethodContainer();
    auto &time_stepper = sph_solver.getTimeStepper();

    auto &air_exposure =main_methods.addInteractionDynamics<
        fluid_dynamics::AirExposureCK>(fluid_air_relation);

    initialization_pipeline.insert_hook(
        InitializationHookPoint::InitialAfterLinearCorrectionMatrix,
        [&air_exposure]()
        {
            air_exposure.exec(0.0);
        });

    // Accumulate air exposure time
    simulation_pipeline.insert_hook(
        SimulationHookPoint::CouplingSynchronization,
        [&air_exposure, &time_stepper]()
        {
            Real dt = time_stepper.getGlobalTimeStepSizeWithScalingRef();
            air_exposure.exec(dt);
        });
}
//=================================================================================================//
} // namespace SPH
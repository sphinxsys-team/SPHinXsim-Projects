
/**
 * @file airfoil_2d.cpp
 * @brief Prescribed vertical plunging of a rigid NACA0012 airfoil.
 */

#include "sphinxsys.h"
#include <cmath>
#include <vector>

using namespace SPH;

//----------------------------------------------------------------------
// Geometry parameters and numerical setup
//----------------------------------------------------------------------
Real chord = 0.1;
Real thickness_ratio = 0.12;
int shape_resolution = 200;

Real global_resolution = 0.001;

constexpr Real plunge_amplitude = 0.003;  //X
constexpr Real plunge_frequency = 4.0;    
constexpr int plunge_cycles = 4;
constexpr int frames_per_cycle = 100;

BoundingBoxd system_domain_bounds(
    Vec2d(-0.02, -0.02),
    Vec2d(0.12, 0.02));

//----------------------------------------------------------------------
// NACA0012 thickness distribution
//----------------------------------------------------------------------
Real nacaThickness(Real xi)
{
    return 5.0 * thickness_ratio * chord *
           (0.2969 * std::sqrt(xi)
            - 0.1260 * xi
            - 0.3516 * std::pow(xi, 2)
            + 0.2843 * std::pow(xi, 3)
            - 0.1036 * std::pow(xi, 4));
}

//----------------------------------------------------------------------
// Generate NACA0012 polygon
//----------------------------------------------------------------------
std::vector<Vecd> createNACA0012Shape()
{
    std::vector<Vecd> points;
    const Real pi = std::acos(-1.0);

    // Upper surface: leading edge to trailing edge
    for (int i = 0; i <= shape_resolution; ++i)
    {
        Real xi = 0.5 *
            (1.0 - std::cos(pi * i / shape_resolution));

        Real y = (i == 0 || i == shape_resolution)
                     ? 0.0 : nacaThickness(xi);

        points.emplace_back(chord * xi, y);
    }

    // Lower surface: trailing edge to leading edge
    for (int i = shape_resolution - 1; i > 0; --i)
    {
        Real xi = 0.5 *
            (1.0 - std::cos(pi * i / shape_resolution));

        points.emplace_back(chord * xi, -nacaThickness(xi));
    }

    // Close polygon
    points.push_back(points.front());

    return points;
}

//----------------------------------------------------------------------
// Define SPHinXsys body shape
//----------------------------------------------------------------------
class NACA0012Shape : public MultiPolygonShape
{
public:
    explicit NACA0012Shape(const std::string &shape_name)
        : MultiPolygonShape(shape_name)
    {
        multi_polygon_.addPolygon(
            createNACA0012Shape(),
            GeometricOps::add);
    }
};

void runPlunging(RealBody &airfoil, BodyStatesRecordingToVtp &recording)
{
    BaseParticles &particles = airfoil.getBaseParticles();
    Vecd *positions = particles.getVariableDataByName<Vecd>("Position");
    Vecd *velocities = particles.registerStateVariableData<Vecd>("Velocity");
    const UnsignedInt particle_count = particles.TotalRealParticles();
    const std::vector<Vecd> reference_positions(positions, positions + particle_count);  // Store reference positions for the plunging motion
    auto &physical_time = airfoil.getSPHSystem().svPhysicalTime();
    recording.addToWrite<Vecd>(airfoil, "Velocity");

    const Real angular_frequency = 2.0 * std::acos(-1.0) * plunge_frequency;
    for (int frame = 0; frame <= plunge_cycles * frames_per_cycle; ++frame)
    {
        const Real time = frame / (frames_per_cycle * plunge_frequency);
        const Real phase = angular_frequency * time;
        const Vecd displacement(0.0, plunge_amplitude * std::sin(phase));
        const Vecd velocity(0.0, plunge_amplitude * angular_frequency * std::cos(phase));

        for (UnsignedInt i = 0; i < particle_count; ++i)
        {
            positions[i] = reference_positions[i] + displacement;  // update Position relative to the reference position
            velocities[i] = velocity;
        }

        physical_time.setValue(time);
        airfoil.setNewlyUpdated();
        recording.writeToFile();
    }
}

int main(int ac, char *av[])
{
    //----------------------------------------------------------------------
    //	Build up -- a SPHSystem
    //----------------------------------------------------------------------
    SPHSystem sph_system(system_domain_bounds, global_resolution);
    sph_system.handleCommandlineOptions(ac, av);
    //----------------------------------------------------------------------
    //	Creating body, materials and particles.
    //----------------------------------------------------------------------
    RealBody airfoil(sph_system, makeShared<NACA0012Shape>("NACA0012"));
    airfoil.defineAdaptation<AdaptiveNearSurface>(1.15, 1.0, 3);
    auto &level_set = airfoil.defineBodyLevelSetShape().cleanLevelSet();
    if (sph_system.RunParticleRelaxation())
    {
        level_set.addCellVariableToWrite<UnsignedInt>("CellPackageIndex").writeLevelSet();
    }
    airfoil.generateParticles<BaseParticles, Lattice>();
    //----------------------------------------------------------------------
    //	Define outputs functions.
    //----------------------------------------------------------------------
    BodyStatesRecordingToVtp airfoil_recording_to_vtp(airfoil);
    airfoil_recording_to_vtp.addToWrite<Real>(airfoil, "SmoothingLengthRatio");

    using namespace relax_dynamics;
    SimpleDynamics<UpdateSmoothingLengthRatioByShape> update_smoothing_length_ratio(airfoil);
    if (!sph_system.RunParticleRelaxation())
    {
        update_smoothing_length_ratio.exec();
        runPlunging(airfoil, airfoil_recording_to_vtp);
        return 0;
    }
    //----------------------------------------------------------------------
    //	Define body relation map.
    //	The contact map gives the topological connections between the bodies,
    //	basically, in the the range of bodies to build neighbor particle lists.
    //----------------------------------------------------------------------
    AdaptiveInnerRelation airfoil_inner(airfoil);
    //----------------------------------------------------------------------
    //	Methods used for particle relaxation.
    //----------------------------------------------------------------------
    SimpleDynamics<RandomizeParticlePosition> random_airfoil_particles(airfoil);
    RelaxationStepLevelSetCorrectionInner relaxation_step(airfoil_inner);
    //----------------------------------------------------------------------
    //	Prepare the simulation with cell linked list, configuration
    //	and case specified initial condition if necessary.
    //----------------------------------------------------------------------
    random_airfoil_particles.exec(0.25);
    relaxation_step.SurfaceBounding().exec();
    update_smoothing_length_ratio.exec();
    //----------------------------------------------------------------------
    //	First output before the simulation.
    //----------------------------------------------------------------------
    airfoil_recording_to_vtp.writeToFile();
    //----------------------------------------------------------------------
    //	Particle relaxation time stepping start here.
    //----------------------------------------------------------------------
    int ite_p = 0;
    while (ite_p < 2000)
    {
        update_smoothing_length_ratio.exec();
        relaxation_step.exec();
        ite_p += 1;
        if (ite_p % 100 == 0)
        {
            std::cout << std::fixed << std::setprecision(9) << "Relaxation steps N = " << ite_p << "\n";
            airfoil_recording_to_vtp.writeToFile(ite_p);
        }
    }
    std::cout << "The physics relaxation process finished !" << std::endl;

    return 0;
}

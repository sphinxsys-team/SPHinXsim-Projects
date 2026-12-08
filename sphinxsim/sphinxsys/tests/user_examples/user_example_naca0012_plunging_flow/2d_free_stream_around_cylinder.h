/**
 * @file 2d_free_stream_around_cylinder.h
 * @brief Flow around a NACA0012 airfoil.
 * @details Simulation of a NACA0012 airfoil in a two-dimensional free-stream flow.
 *
 * Based on the original cylinder flow example by
 * Xiangyu Hu and Shuoguo Zhang.
 *
 * Modified for the bachelor thesis on fish swimming
 * and reinforcement learning.
 */

#ifndef NACA0012_FLOW_H
#define NACA0012_FLOW_H

#include "sphinxsys.h"
#include <cmath>
#include <vector>

using namespace SPH;
//----------------------------------------------------------------------
//	Basic geometry parameters and numerical setup.
//----------------------------------------------------------------------
Real DL = 0.5;                               /**< Channel length. */
Real DH = 0.15;                               /**< Channel height. */

Real particle_spacing_ref = 0.001;              /**< Initial reference particle spacing. */
Real DL_sponge = particle_spacing_ref * 20.0; /**< Sponge region to impose emitter. */
Real BW = 4.0 * particle_spacing_ref;         /**< Sponge region to impose injection. */

// Airfoil parameters
Real chord = 0.1;
Real thickness_ratio = 0.12;
int shape_resolution = 200;

Real airfoil_x = 0.05;
Real airfoil_y = 0.5 * DH;

// Observation locations
StdVec<Vecd> observation_locations = {
    Vecd(0.20, 0.5 * DH),
    Vecd(0.25, 0.5 * DH),
    Vecd(0.30, 0.5 * DH)
};

// Prescribed plunging motion

constexpr Real plunge_amplitude = 0.003;
constexpr Real plunge_frequency = 4.0;

const Real plunge_omega =
    2.0 * std::acos(-1.0) * plunge_frequency;

    
//----------------------------------------------------------------------
// Fluid properties
//----------------------------------------------------------------------
Real rho0_f = 1000.0;
Real U_f = 0.2;
Real c_f = 10.0 * U_f;

Real Re = 10000.0;
Real mu_f = rho0_f * U_f * chord / Re;

Real inflow_ramp_time = 0.25;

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
// Generate airfoil polygon
//----------------------------------------------------------------------
std::vector<Vecd> createNACA0012Shape()
{
    std::vector<Vecd> points;
    const Real pi = std::acos(-1.0);

    // Upper surface
    for (int i = 0; i <= shape_resolution; ++i)
    {
        Real xi = 0.5 *
            (1.0 - std::cos(pi * i / shape_resolution));

        Real y = (i == 0 || i == shape_resolution)
                     ? 0.0 : nacaThickness(xi);

        points.emplace_back(
            airfoil_x + chord * xi,
            airfoil_y + y);
    }

    // Lower surface
    for (int i = shape_resolution - 1; i > 0; --i)
    {
        Real xi = 0.5 *
            (1.0 - std::cos(pi * i / shape_resolution));

        points.emplace_back(
            airfoil_x + chord * xi,
            airfoil_y - nacaThickness(xi));
    }

    points.push_back(points.front());

    return points;
}

//----------------------------------------------------------------------
// Water domain and boundary regions
//----------------------------------------------------------------------
std::vector<Vecd> water_block_shape{
    Vecd(-DL_sponge, 0.0),
    Vecd(-DL_sponge, DH),
    Vecd(DL, DH),
    Vecd(DL, 0.0),
    Vecd(-DL_sponge, 0.0)
};

Vec2d emitter_halfsize =
    Vec2d(0.5 * BW, 0.5 * DH);

Vec2d emitter_translation =
    Vec2d(-DL_sponge, 0.0) + emitter_halfsize;

Vec2d emitter_buffer_halfsize =
    Vec2d(0.5 * DL_sponge, 0.5 * DH);

Vec2d emitter_buffer_translation =
    Vec2d(-DL_sponge, 0.0) + emitter_buffer_halfsize;

Vec2d disposer_halfsize =
    Vec2d(0.5 * BW, 0.75 * DH);

Vec2d disposer_translation =
    Vec2d(DL, DH + 0.25 * DH) - disposer_halfsize;

//----------------------------------------------------------------------
// Water body geometry
//----------------------------------------------------------------------
class WaterBlock : public MultiPolygonShape
{
public:
    explicit WaterBlock(const std::string &shape_name)
        : MultiPolygonShape(shape_name)
    {
        multi_polygon_.addPolygon(
            water_block_shape, GeometricOps::add);

        multi_polygon_.addPolygon(
            createNACA0012Shape(), GeometricOps::sub);
    }
};

//----------------------------------------------------------------------
// Solid airfoil geometry
//----------------------------------------------------------------------
class NACA0012Shape : public MultiPolygonShape
{
public:
    explicit NACA0012Shape(const std::string &shape_name)
        : MultiPolygonShape(shape_name)
    {
        multi_polygon_.addPolygon(
            createNACA0012Shape(), GeometricOps::add);
    }
};

//----------------------------------------------------------------------
// Free-stream velocity boundary condition
//----------------------------------------------------------------------
struct FreeStreamVelocity
{
    Real u_ref_, t_ref_;

    template <class BoundaryConditionType>
    FreeStreamVelocity(BoundaryConditionType &boundary_condition)
        : u_ref_(U_f), t_ref_(inflow_ramp_time) {}

    Vecd operator()(Vecd &position,
                    Vecd &velocity,
                    Real current_time)
    {
        Vecd target_velocity = Vecd::Zero();

        target_velocity[0] =
            current_time < t_ref_
                ? 0.5 * u_ref_ *
                    (1.0 - std::cos(Pi * current_time / t_ref_))
                : u_ref_;

        return target_velocity;
    }
};

#endif
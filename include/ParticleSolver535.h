

#ifndef N_BODY_PARTICLESOLVER535_H
#define N_BODY_PARTICLESOLVER535_H

#include "ParticleSolver.h"


class ParticleSolver535: public ParticleSolver  {
public:
    ParticleSolver535(float timeStep, float squaredSoftening);
    void updateParticlePositions(ParticleSystem *particles) override;
    bool usesGPU() override;
    float getSquaredSoftening() override;


protected:
    float squaredSoftening;
    float G;
    float timeStep;
    void computeGravityForce(ParticleSystem *particles, const unsigned int particleId);
};


#endif //N_BODY_PARTICLESOLVERCPUSEQUENTIAL_H
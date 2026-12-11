#ifndef PARTICLESIMULATION_H
#define PARTICLESIMULATION_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include "ParticleSystem.h"
#include "ParticleSystemCubeInitializer.h"
#include "ParticleSystemGalaxyInitializer.h"
#include "ParticleSolver.h"
#include "ParticleDrawer.h"
#include "OpenGLBuffer.h"
#include <memory>

class ParticleSimulation {
public:
    virtual void update();
    virtual void draw(float dt);
    ParticleDrawer* getParticleDrawer() const {
		return this->particleDrawer.get();
    }
    ParticleSimulation(
        std::unique_ptr<ParticleSystemInitializer> particleSystemInitializer,
        std::unique_ptr<ParticleSolver> particleSysSolver,
        glm::vec3 worldDim,
        glm::vec2 windowDim
    );
    ~ParticleSimulation();

    // ---- COMP 535: fault tolerance (checkpoint / restart) ----
    // Every rank must call this (it uses MPI collectives). Only rank 0 writes the file.
    void saveCheckpoint();
    void setCheckpointEvery(unsigned long steps) { this->checkpointEvery = steps; }
    void setStepCount(unsigned long step) { this->stepCount = step; }
    unsigned long getStepCount() const { return this->stepCount; }
    double getCheckpointSeconds() const { return this->checkpointSeconds; }
    unsigned int getNumParticles() const { return this->particleSystem ? this->particleSystem->size() : 0; }

protected:
    std::unique_ptr<ParticleSolver> particleSolver;
	std::unique_ptr<ParticleDrawer> particleDrawer;
    std::unique_ptr<ParticleSystem> particleSystem;
    GLsync gSync = nullptr;

    unsigned long stepCount = 0;
    unsigned long checkpointEvery = 100;   // 0 = never save
    double checkpointSeconds = 0.0;        // total time spent saving checkpoints

    void lockParticlesBuffer();
    void waitParticlesBuffer();
    void syncInitialState();


};
#endif // PARTICLESIMULATION_H

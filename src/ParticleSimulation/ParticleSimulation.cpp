#include "ParticleSimulation.h"
#include <mpi.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <vector>
#include <string>
#include <cstdio>
#include <cstdlib>

ParticleSimulation::ParticleSimulation(
    std::unique_ptr<ParticleSystemInitializer> particleSystemInitializer,
    std::unique_ptr<ParticleSolver> particleSysSolver,
    glm::vec3 worldDim,
    glm::vec2 windowDim
)
{
    this->particleSolver = std::move(particleSysSolver);
    this->particleSystem = particleSystemInitializer->generateParticles(worldDim, particleSolver->usesGPU());
    this->particleDrawer = std::make_unique<ParticleDrawer>(worldDim, windowDim);
}

ParticleSimulation::~ParticleSimulation() = default;

void ParticleSimulation::draw(const float dt) {
    if (!this->particleSystem || !this->particleDrawer) return;
    this->particleDrawer->draw(this->particleSystem->size(), dt);
    if (particleSolver && particleSolver->usesGPU()) return;
    this->lockParticlesBuffer();
}

void ParticleSimulation::update() {
    if (!this->particleSolver || !this->particleSystem) return;
    this->particleSolver->updateParticlePositions(this->particleSystem.get());
    this->stepCount++;
    if (!particleSolver->usesGPU() && this->stepCount % 100 == 0) {
        this->saveCheckpoint();
    }
    if (particleSolver->usesGPU()) return;
    this->waitParticlesBuffer();
}

void ParticleSimulation::lockParticlesBuffer()
{
    if (this->gSync)
    {
        glDeleteSync(this->gSync);
    }
    this->gSync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
}

void ParticleSimulation::waitParticlesBuffer()
{
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    if (gSync) {
        GLenum waitReturn;
        do {
            waitReturn = glClientWaitSync(gSync, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000);
        } while (waitReturn == GL_TIMEOUT_EXPIRED);
    }
}

void ParticleSimulation::saveCheckpoint() {
    int rank = 0, size = 1;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);
    const size_t n = this->particleSystem->size();

    // Gather every rank's velocity slice onto rank 0
    // (same split as ParticleSolver535's computeRankRange)
    if (size > 1) {
        std::vector<int> counts(size), displs(size);
        int offset = 0;
        for (int r = 0; r < size; r++) {
            size_t base = n / size, rem = n % size;
            size_t count = base + (static_cast<size_t>(r) < rem ? 1 : 0);
            counts[r] = static_cast<int>(count * 4);   // 4 floats per vec4
            displs[r] = offset;
            offset += counts[r];
        }
        float* vel = reinterpret_cast<float*>(this->particleSystem->getVelocities());
        if (rank == 0) {
            MPI_Gatherv(MPI_IN_PLACE, 0, MPI_FLOAT,
                        vel, counts.data(), displs.data(), MPI_FLOAT, 0, MPI_COMM_WORLD);
        } else {
            MPI_Gatherv(vel + displs[rank], counts[rank], MPI_FLOAT,
                        nullptr, nullptr, nullptr, MPI_FLOAT, 0, MPI_COMM_WORLD);
        }
    }

    // Rank 0 writes the file (temp file first, then rename,
    // so a crash mid-write never leaves a broken checkpoint)
    if (rank == 0) {
        const char* dirEnv = std::getenv("CHECKPOINT_DIR");
        std::string dir = dirEnv ? std::string(dirEnv) + "/" : "";
        std::string tmpPath   = dir + "checkpoint.tmp";
        std::string finalPath = dir + "checkpoint.txt";
        {
            std::ofstream out(tmpPath);
            out << std::setprecision(9) << *this->particleSystem;
        }
        std::remove(finalPath.c_str());
        std::rename(tmpPath.c_str(), finalPath.c_str());
        std::cout << "Checkpoint saved at step " << this->stepCount << std::endl;
    }
}
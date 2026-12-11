#include "RenderLoop.h"
#include <mpi.h>

RenderLoop::RenderLoop(const Window& win, bool showFps, bool vSync) :
    window(win),
    renderTimer(RenderTimer(showFps, vSync)),
    pauseSimulation(true)
{}

RenderLoop::RenderLoop() = default;

void RenderLoop::runLoop(std::shared_ptr<ParticleSimulation> particleSimulation) {
    int rank = 0;
    int world_size = 1;
    int mpi_initialized = 0;
    MPI_Initialized(&mpi_initialized);
    if (mpi_initialized) {
        MPI_Comm_rank(MPI_COMM_WORLD, &rank);
        MPI_Comm_size(MPI_COMM_WORLD, &world_size);
    }

    int running = 1;
    int paused = this->pauseSimulation ? 1 : 0;

    while (true) {
        if (rank == 0) {
            glfwPollEvents();
            running = glfwWindowShouldClose(this->window.getWindow()) ? 0 : 1;
            if (this->maxSteps > 0 && particleSimulation && particleSimulation->getStepCount() >= this->maxSteps) {
                running = 0;   // -steps reached: stop by itself (stats print when the program exits)
            }
            paused = this->pauseSimulation ? 1 : 0;
        }

        if (world_size > 1) {
            int state[2] = {running, paused};
            MPI_Bcast(state, 2, MPI_INT, 0, MPI_COMM_WORLD);
            running = state[0];
            paused = state[1];
            this->pauseSimulation = (paused != 0);
        }

        if (!running) {
            break;
        }

        if (rank == 0) {
            this->renderTimer.updateTime(this->window, this->pauseSimulation);
        }

        if (!this->pauseSimulation && particleSimulation) {
            particleSimulation->update();
        }

        if (rank == 0 && particleSimulation) {
            particleSimulation->draw(renderTimer.getDeltaTime());
            glfwSwapBuffers(this->window.getWindow());
        }
    }
}

void RenderLoop::setPauseSimulation(bool pause) {
    this->pauseSimulation = pause;
}

void RenderLoop::setMaxSteps(unsigned long steps) {
    this->maxSteps = steps;
    if (steps > 0) {
        this->pauseSimulation = false;   // with -steps, start right away (no need to press Space)
    }
}

int RenderLoop::getIteration() {
    return this->renderTimer.getIteration();
}

RenderLoop::~RenderLoop() {
    this->renderTimer.printFinalStats();
}
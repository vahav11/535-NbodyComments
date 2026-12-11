

#ifndef N_BODY_RENDERLOOP_H
#define N_BODY_RENDERLOOP_H
#include "Window.h"
#include "ParticleSimulation.h"
#include "RenderTimer.h"
#include <memory>

class RenderLoop {
public:
    RenderLoop();
    RenderLoop(const Window& win, bool showFps, bool vSync);
    void runLoop(std::shared_ptr<ParticleSimulation> particleSimulation);
    void setPauseSimulation(bool pause);
    bool getPauseSimulation() {
        return this->pauseSimulation;
    }
    int getIteration();
    // COMP 535: stop on its own when the simulation reaches this step (0 = run until the window closes).
    void setMaxSteps(unsigned long steps);
    ~RenderLoop();
private:
    Window window;
    RenderTimer renderTimer;
    bool pauseSimulation = true;
    unsigned long maxSteps = 0;
};


#endif //N_BODY_RENDERLOOP_H

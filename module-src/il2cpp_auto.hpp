#pragma once

struct AutoPlayer {
    float headX, headY, headZ;
    float feetX, feetY, feetZ;
    float health;
};

void il2cppAutoStart();
void il2cppAutoStatus(char* out, int len);
int  il2cppAutoGetPlayers(AutoPlayer* out, int max);
bool il2cppAutoWorldToScreen(float x, float y, float z, int sw, int sh, float* outX, float* outY);

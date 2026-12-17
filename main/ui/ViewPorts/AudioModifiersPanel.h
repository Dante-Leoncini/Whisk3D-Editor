#ifndef W3D_AUDIO_MODIFIERS_PANEL_H
#define W3D_AUDIO_MODIFIERS_PANEL_H

#include <string>

class Properties;
class Sound;

void BuildAudioModifiersPanel(Properties& panel);
void UpdateAudioModifiersPanel(Properties& panel, Sound* sound, const std::string& resource);
void ForgetAudioModifiersPanel(Properties& panel);

#endif

#pragma once
// Narrow, source-level compatibility interface for the PS2 runtime's host operations.
// This is not the complete raylib API. No frame generation shaders are advertised.
#include <cstdint>
struct Vector2 { float x, y; };
struct Rectangle { float x, y, width, height; };
struct Color { uint8_t r,g,b,a; };
inline constexpr Color BLACK{0,0,0,255}, WHITE{255,255,255,255}, BLANK{0,0,0,0}, MAGENTA{255,0,255,255};
struct Image { void *data; int width,height,mipmaps,format; };
struct Texture2D { unsigned id; int width,height,mipmaps,format; };
struct RenderTexture2D { unsigned id; Texture2D texture, depth; };
struct Shader { unsigned id; int *locs; };
struct Font { int baseSize,glyphCount,glyphPadding;Texture2D texture;void* recs;void* glyphs; };
struct AudioStream { void *buffer; void *processor; unsigned sampleRate,sampleSize,channels; };
struct Sound { AudioStream stream; unsigned frameCount; };
struct Wave { unsigned frameCount,sampleRate,sampleSize,channels; void *data; };
using AudioCallback = void (*)(void *, unsigned);
enum { FLAG_WINDOW_RESIZABLE=4, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8=7, TEXTURE_FILTER_POINT=0, TEXTURE_FILTER_BILINEAR=1, SHADER_UNIFORM_FLOAT=0, SHADER_UNIFORM_VEC2=1 };
enum { FLAG_VSYNC_HINT=64, FLAG_WINDOW_UNDECORATED=8, FLAG_WINDOW_TOPMOST=4096, BLEND_CUSTOM=6,
SHADER_UNIFORM_INT=4, TEXTURE_FILTER_TRILINEAR=2 };
enum { KEY_NULL=0,KEY_SPACE=32,KEY_APOSTROPHE=39,KEY_COMMA=44,KEY_MINUS=45,KEY_PERIOD=46,KEY_SLASH=47,
KEY_ZERO=48,KEY_ONE,KEY_TWO,KEY_THREE,KEY_FOUR,KEY_FIVE,KEY_SIX,KEY_SEVEN,KEY_EIGHT,KEY_NINE,
KEY_SEMICOLON=59,KEY_EQUAL=61,KEY_A=65,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F,KEY_G,KEY_H,KEY_I,KEY_J,KEY_K,KEY_L,KEY_M,KEY_N,KEY_O,KEY_P,KEY_Q,KEY_R,KEY_S,KEY_T,KEY_U,KEY_V,KEY_W,KEY_X,KEY_Y,KEY_Z,
KEY_LEFT_BRACKET=91,KEY_BACKSLASH=92,KEY_RIGHT_BRACKET=93,KEY_GRAVE=96,
KEY_ESCAPE=256,KEY_ENTER,KEY_TAB,KEY_BACKSPACE,KEY_INSERT,KEY_DELETE,KEY_RIGHT,KEY_LEFT,KEY_DOWN,KEY_UP,KEY_PAGE_UP,KEY_PAGE_DOWN,KEY_HOME,KEY_END,
KEY_F1=290,KEY_F2,KEY_F3,KEY_F4,KEY_F5,KEY_F6,KEY_F7,KEY_F8,KEY_F9,KEY_F10,KEY_F11,KEY_F12,
KEY_KP_0=320,KEY_KP_1,KEY_KP_2,KEY_KP_3,KEY_KP_4,KEY_KP_5,KEY_KP_6,KEY_KP_7,KEY_KP_8,KEY_KP_9,KEY_KP_DECIMAL,KEY_KP_DIVIDE,KEY_KP_MULTIPLY,KEY_KP_SUBTRACT,KEY_KP_ADD,KEY_KP_ENTER,KEY_KP_EQUAL,
KEY_LEFT_SHIFT=340,KEY_LEFT_CONTROL,KEY_LEFT_ALT,KEY_LEFT_SUPER,KEY_RIGHT_SHIFT,KEY_RIGHT_CONTROL,KEY_RIGHT_ALT };
enum { MOUSE_BUTTON_LEFT=0,MOUSE_BUTTON_RIGHT,MOUSE_BUTTON_MIDDLE,MOUSE_BUTTON_SIDE,MOUSE_BUTTON_EXTRA };
enum { GAMEPAD_BUTTON_UNKNOWN=0,GAMEPAD_BUTTON_LEFT_FACE_UP,GAMEPAD_BUTTON_LEFT_FACE_RIGHT,GAMEPAD_BUTTON_LEFT_FACE_DOWN,GAMEPAD_BUTTON_LEFT_FACE_LEFT,
 GAMEPAD_BUTTON_RIGHT_FACE_UP,GAMEPAD_BUTTON_RIGHT_FACE_RIGHT,GAMEPAD_BUTTON_RIGHT_FACE_DOWN,GAMEPAD_BUTTON_RIGHT_FACE_LEFT,
 GAMEPAD_BUTTON_LEFT_TRIGGER_1,GAMEPAD_BUTTON_LEFT_TRIGGER_2,GAMEPAD_BUTTON_RIGHT_TRIGGER_1,GAMEPAD_BUTTON_RIGHT_TRIGGER_2,
 GAMEPAD_BUTTON_MIDDLE_LEFT,GAMEPAD_BUTTON_MIDDLE,GAMEPAD_BUTTON_MIDDLE_RIGHT,GAMEPAD_BUTTON_LEFT_THUMB,GAMEPAD_BUTTON_RIGHT_THUMB };
enum { GAMEPAD_AXIS_LEFT_X,GAMEPAD_AXIS_LEFT_Y,GAMEPAD_AXIS_RIGHT_X,GAMEPAD_AXIS_RIGHT_Y,GAMEPAD_AXIS_LEFT_TRIGGER,GAMEPAD_AXIS_RIGHT_TRIGGER };
void SetConfigFlags(unsigned flags);
void InitWindow(int width,int height,const char *title);
bool IsWindowReady();
void CloseWindow();
bool WindowShouldClose();
void ToggleBorderlessWindowed();
int GetScreenWidth();
int GetScreenHeight();
void SetTargetFPS(int fps);
double GetTime();
void BeginDrawing();
void EndDrawing();
void ClearBackground(Color color);
Image GenImageColor(int width,int height,Color color);
void UnloadImage(Image image);
bool ExportImage(Image image,const char *fileName);
Texture2D LoadTextureFromImage(Image image);
void UnloadTexture(Texture2D texture);
void UpdateTexture(Texture2D texture,const void *pixels);
void UpdateTextureRec(Texture2D texture,Rectangle rec,const void *pixels);
void SetTextureFilter(Texture2D texture,int filter);
void DrawTexturePro(Texture2D texture,Rectangle source,Rectangle dest,Vector2 origin,float rotation,Color tint);
// Runtime's optional desktop-only frame generation is compiled but disabled.
Shader LoadShaderFromMemory(const char*, const char*);
int GetShaderLocation(Shader, const char*);
void SetShaderValue(Shader,int,const void*,int);
void SetShaderValueTexture(Shader,int,Texture2D);
void BeginShaderMode(Shader);
void EndShaderMode();
void UnloadShader(Shader);
RenderTexture2D LoadRenderTexture(int,int);
bool IsRenderTextureValid(RenderTexture2D);
void UnloadRenderTexture(RenderTexture2D);
void BeginTextureMode(RenderTexture2D);
void EndTextureMode();
bool IsGamepadAvailable(int gamepad);
bool IsGamepadButtonDown(int gamepad,int button);
float GetGamepadAxisMovement(int gamepad,int axis);
bool IsKeyDown(int key);
void InitAudioDevice();
bool IsAudioDeviceReady();
void CloseAudioDevice();
AudioStream LoadAudioStream(unsigned rate,unsigned bits,unsigned channels);
bool IsAudioStreamValid(AudioStream);
void SetAudioStreamCallback(AudioStream,AudioCallback);
void PlayAudioStream(AudioStream);
void StopAudioStream(AudioStream);
void UnloadAudioStream(AudioStream);
Wave LoadWaveFromMemory(const char*,const unsigned char*,int);
void UnloadWave(Wave);
Sound LoadSoundFromWave(Wave);
void SetSoundPitch(Sound,float);
void SetSoundVolume(Sound,float);
void PlaySound(Sound);
void StopSound(Sound);
void UnloadSound(Sound);
bool IsSoundPlaying(Sound);

void SetExitKey(int);
void SetWindowTitle(const char*);
void SetWindowSize(int,int);
void SetWindowPosition(int,int);
Vector2 GetWindowPosition();
int GetCurrentMonitor();
Vector2 GetMonitorPosition(int);
int GetMonitorWidth(int);
int GetMonitorHeight(int);
int GetMonitorRefreshRate(int);
void ToggleFullscreen();
void SetWindowState(unsigned);
void ClearWindowState(unsigned);
bool IsWindowState(unsigned);
bool IsWindowFocused();
void* GetWindowHandle();
bool IsKeyPressed(int);
int GetKeyPressed();
bool IsGamepadButtonPressed(int,int);
const char* GetGamepadName(int);
int SetGamepadMappings(const char*);
bool IsMouseButtonDown(int);
bool IsMouseButtonPressed(int);
Vector2 GetMouseDelta();
float GetMouseWheelMove();
void DisableCursor();
void EnableCursor();
void SetAudioStreamBufferSizeDefault(int);
void SetMasterVolume(float);
Wave LoadWave(const char*);
Color Fade(Color,float);
void DrawRectangleRec(Rectangle,Color);
void DrawRectangle(int,int,int,int,Color);
void DrawRectangleRounded(Rectangle,float,int,Color);
Font GetFontDefault();
Vector2 MeasureTextEx(Font,const char*,float,float);
void DrawTextEx(Font,const char*,Vector2,float,float,Color);
void BeginBlendMode(int);
void EndBlendMode();
Image LoadImageFromScreen();
Image LoadImageFromTexture(Texture2D);

bool IsShaderValid(Shader);
void WaveFormat(Wave*,int,int,int);

#pragma once
// Verejne rozhrani pluginu RBR 1.02. Poradi virtualnich funkci se nesmi menit.
class IPlugin { public:
  virtual ~IPlugin() {}
  virtual const char* GetName() = 0;
  virtual void DrawFrontEndPage() = 0;
  virtual void DrawResultsUI() = 0;
  virtual void HandleFrontEndEvents(char key, bool up, bool down, bool left, bool right, bool select) = 0;
  virtual void TickFrontEndPage(float dt) = 0;
  virtual void StageStarted(int map, const char* player, bool falseStart) = 0;
  virtual void HandleResults(float cp1, float cp2, float finish, const char* player) = 0;
  virtual void CheckPoint(float t, int id, const char* player) = 0;
};
class IRBRGame { public:
  virtual bool StartGame(int map, int car, const int weather, const int tyre, const char* setup) = 0;
  virtual void WriteGameMessage(const char* t, float time, float x, float y) = 0;
  virtual void WriteText(float x, float y, const char* t) = 0;
  virtual void DrawBox(unsigned box, float x, float y) = 0;
  virtual void DrawFlatBox(float x, float y, float w, float h) = 0;
  virtual void DrawBlackOut(float x, float y, float w, float h) = 0;
  virtual void DrawSelection(float x, float y, float w, float h = 21.0f) = 0;
  virtual void DrawCarIcon(float x, float y, int car) = 0;
  virtual void SetDrawMode(unsigned m) = 0;
  virtual void ReSetDrawMode(unsigned m) = 0;
  virtual void SetFont(int font) = 0;        // 0 mala, 1 velka, 2 debug, 3 nadpis
  virtual void SetMenuColor(int c) = 0;      // 0 pozadi, 1 vyber, 2 ikona, 3 text, 4 nadpis
  virtual void SetColor(float r, float g, float b, float a) = 0;
  virtual const int GetLanguage() = 0;
};

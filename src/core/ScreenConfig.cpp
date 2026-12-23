#include "pch.h"
#include "ScreenConfig.h"

S32 Screen::width_  = Graphics::kDefaultWidth;
S32 Screen::height_ = Graphics::kDefaultHeight;
S32 Screen::widthInBytes_ = Screen::width_ * sizeof(Pixel);
S32 Screen::heightInBytes_ = Screen::height_ * sizeof(Pixel);
S32 Screen::sizeInPixels_ = Screen::width_ * Screen::height_;
S32 Screen::sizeInBytes_ = Screen::sizeInPixels_ * sizeof(Pixel);
S32 Screen::sizeInDoublePixels_ = Screen::sizeInPixels_ * sizeof(Pixel) * 2;

S32 Ring::width_ = Graphics::kDefaultWidth;
S32 Ring::height_ = Graphics::kDefaultHeight;
S32 Ring::widthInBytes_ = Ring::width_ * sizeof(Pixel);
S32 Ring::sizeInPixels_ = Ring::width_ * Ring::height_;
S32 Ring::sizeInBytes_ = Ring::sizeInPixels_ * sizeof(Pixel);

S32 RendererTarget::width_ = Graphics::kDefaultWidth;
S32 RendererTarget::height_ = Graphics::kDefaultHeight;

bool Screen::resolutionFromIni_ = false;
bool Screen::targetResolved_ = false;
bool Screen::windowed_ = false;
S32 Screen::targetWidth_ = Graphics::kDefaultWidth;
S32 Screen::targetHeight_ = Graphics::kDefaultHeight;
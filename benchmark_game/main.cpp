#include <iostream>
#include <fstream>
#include <chrono>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <string>
#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

const int SCREEN_WIDTH = 800;
const int SCREEN_HEIGHT = 600;

enum GameState { MENU, PLAY_CPU, PLAY_RAM, PLAY_GPU };

struct Enemy {
	float x, y;
	float speed;
};

SDL_Texture* loadTexture(const std::string& path, SDL_Renderer* renderer) {
	SDL_Texture* newTexture = nullptr;
	SDL_Surface* loadedSurface = IMG_Load(path.c_str());
	if (loadedSurface != nullptr) {
		newTexture = SDL_CreateTextureFromSurface(renderer, loadedSurface);
		SDL_FreeSurface(loadedSurface);
	}
	return newTexture;
}

void renderText(SDL_Renderer* renderer, TTF_Font* font, const std::string& text, int x, int y, SDL_Color color, bool center = false, int btnW = 0, int btnH = 0) {
	if (!font) return;
	SDL_Surface* surface = TTF_RenderText_Blended(font, text.c_str(), color);
	if (surface) {
		SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
		SDL_Rect rect = { x, y, surface->w, surface->h };
		if (center) {
			rect.x = x + (btnW - surface->w) / 2;
			rect.y = y + (btnH - surface->h) / 2;
		}
		SDL_RenderCopy(renderer, texture, nullptr, &rect);
		SDL_FreeSurface(surface);
		SDL_DestroyTexture(texture);
	}
}

int main(int argc, char* argv[]) {
	// 1. Grafik ve Kontrolcü alt sistemlerini başlat
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) {
		std::cout << "SDL Grafik Hatasi: " << SDL_GetError() << std::endl;
		return -1;
	}

	// 2. Ses alt sistemini bağımsız başlat
	bool audioEnabled = true;
	if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
		std::cout << "Uyari: Ses donanimi bulunamadi. Sessiz modda devam ediliyor." << std::endl;
		audioEnabled = false;
	} else {
		if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) < 0) {
			std::cout << "Uyari: Mix_OpenAudio hatasi: " << Mix_GetError() << std::endl;
			audioEnabled = false;
		}
	}

	if (!(IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG)) {
		std::cout << "IMG_Init Hatasi: " << IMG_GetError() << std::endl;
		return -1;
	}
	if (TTF_Init() == -1) {
		std::cout << "TTF_Init Hatasi: " << TTF_GetError() << std::endl;
		return -1;
	}

	// 3. DRM ekranının aktif doğal çözünürlüğünü al
	SDL_DisplayMode currentMode;
	if (SDL_GetDesktopDisplayMode(0, &currentMode) != 0) {
		currentMode.w = SCREEN_WIDTH;
		currentMode.h = SCREEN_HEIGHT;
	}

	std::cout << "DRM Aktif Ekran Cozunurlugu: " << currentMode.w << "x" << currentMode.h << std::endl;

	// Pencereyi DRM konnektörünün doğal boyutlarında açıyoruz
	SDL_Window* window = SDL_CreateWindow(
		"ARM vs RISC-V Benchmark",
		SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
		currentMode.w, currentMode.h,
		SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_SHOWN
	);
	if (!window) {
		std::cout << "Pencere Olusturma Hatasi: " << SDL_GetError() << std::endl;
		return -1;
	}

	// 4. Doğrudan DRM Dumb Buffer (Software) Renderer kullanıyoruz.
	// Bu sayede QEMU'da EGL/Mesa katmanı devre dışı kalır ve CRTC/pageflip hatası oluşmaz.
	SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
	if (!renderer) {
		std::cout << "Renderer Olusturma Hatasi: " << SDL_GetError() << std::endl;
		return -1;
	}

	// Çizim alanını ve benchmark hesaplamasını 800x600'e sabitler
	SDL_RenderSetLogicalSize(renderer, SCREEN_WIDTH, SCREEN_HEIGHT);

	SDL_Texture* texBg = loadTexture("assets/bg.png", renderer);
	SDL_Texture* texPlayer = loadTexture("assets/player.png", renderer);
	SDL_Texture* texEnemy = loadTexture("assets/enemy.png", renderer);
	SDL_Texture* texParticle = loadTexture("assets/particle.png", renderer);
	SDL_Texture* texButton = loadTexture("assets/button.png", renderer);

	TTF_Font* font = TTF_OpenFont("assets/font.ttf", 24);

	Mix_Music* bgMusic = nullptr;
	Mix_Chunk* hitSound = nullptr;
	if (audioEnabled) {
		bgMusic = Mix_LoadMUS("test.wav");
		if (bgMusic) Mix_PlayMusic(bgMusic, -1);

		hitSound = Mix_LoadWAV("assets/hit.ogg");
	}

	std::ofstream csvCPU("benchmark_CPU.csv");
	csvCPU << "TimeSinceTestStart(ms),FrameTime(ms),PlayerX,PlayerY,EnemyCount\n";

	std::ofstream csvRAM("benchmark_RAM.csv");
	csvRAM << "TimeSinceTestStart(ms),FrameTime(ms),PlayerX,PlayerY,EnemyCount\n";

	std::ofstream csvGPU("benchmark_GPU.csv");
	csvGPU << "TimeSinceTestStart(ms),FrameTime(ms),PlayerX,PlayerY,EnemyCount\n";

	bool quit = false;
	SDL_Event e;
	GameState currentState = MENU;

	SDL_Rect btnCPU = { 300, 150, 200, 80 };
	SDL_Rect btnRAM = { 300, 250, 200, 80 };
	SDL_Rect btnGPU = { 300, 350, 200, 80 };

	float playerX = SCREEN_WIDTH / 2.0f;
	float playerY = SCREEN_HEIGHT / 2.0f;
	double deltaTime = 0.016;
	auto programStartTime = std::chrono::high_resolution_clock::now();
	double lastHitTime = 0;

	std::vector<int> ramTestBuffer;
	std::vector<Enemy> enemies;

	while (!quit) {
		auto frameStartTime = std::chrono::high_resolution_clock::now();

		while (SDL_PollEvent(&e) != 0) {
			if (e.type == SDL_QUIT) quit = true;

			if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) {
				currentState = MENU;
			}

			if (currentState == MENU && e.type == SDL_MOUSEBUTTONDOWN) {
				int mouseX, mouseY;
				SDL_GetMouseState(&mouseX, &mouseY);
				if (mouseX >= btnCPU.x && mouseX <= btnCPU.x + btnCPU.w && mouseY >= btnCPU.y && mouseY <= btnCPU.y + btnCPU.h) currentState = PLAY_CPU;
				else if (mouseX >= btnRAM.x && mouseX <= btnRAM.x + btnRAM.w && mouseY >= btnRAM.y && mouseY <= btnRAM.y + btnRAM.h) currentState = PLAY_RAM;
				else if (mouseX >= btnGPU.x && mouseX <= btnGPU.x + btnGPU.w && mouseY >= btnGPU.y && mouseY <= btnGPU.y + btnGPU.h) currentState = PLAY_GPU;

				if (currentState != MENU) {
					programStartTime = std::chrono::high_resolution_clock::now();
					enemies.clear();
					playerX = SCREEN_WIDTH / 2.0f;
					playerY = SCREEN_HEIGHT / 2.0f;
					lastHitTime = 0;
				}
			}
		}

		SDL_RenderClear(renderer);

		if (currentState == MENU) {
			SDL_SetRenderDrawColor(renderer, 30, 30, 40, 255);
			SDL_RenderClear(renderer);
			if (texButton) {
				SDL_RenderCopy(renderer, texButton, nullptr, &btnCPU);
				SDL_RenderCopy(renderer, texButton, nullptr, &btnRAM);
				SDL_RenderCopy(renderer, texButton, nullptr, &btnGPU);
			}
			SDL_Color textColor = {255, 255, 255, 255};
			renderText(renderer, font, "CPU TEST", btnCPU.x, btnCPU.y, textColor, true, btnCPU.w, btnCPU.h);
			renderText(renderer, font, "RAM TEST", btnRAM.x, btnRAM.y, textColor, true, btnRAM.w, btnRAM.h);
			renderText(renderer, font, "GPU TEST", btnGPU.x, btnGPU.y, textColor, true, btnGPU.w, btnGPU.h);
		}
		else {
			const Uint8* keys = SDL_GetKeyboardState(NULL);
			if (keys[SDL_SCANCODE_UP]) playerY -= 200.0f * deltaTime;
			if (keys[SDL_SCANCODE_DOWN]) playerY += 200.0f * deltaTime;
			if (keys[SDL_SCANCODE_LEFT]) playerX -= 200.0f * deltaTime;
			if (keys[SDL_SCANCODE_RIGHT]) playerX += 200.0f * deltaTime;

			if (texBg) {
				for (int x = 0; x < SCREEN_WIDTH; x += 64) {
					for (int y = 0; y < SCREEN_HEIGHT; y += 64) {
						SDL_Rect bgRect = { x, y, 64, 64 };
						SDL_RenderCopy(renderer, texBg, nullptr, &bgRect);
					}
				}
			}

			if (rand() % 10 == 0 && enemies.size() < 100) {
				float spawnX = (rand() % 2 == 0) ? -50 : SCREEN_WIDTH + 50;
				float spawnY = rand() % SCREEN_HEIGHT;
				enemies.push_back({ spawnX, spawnY, 80.0f });
			}

			volatile double dummy = 0.0;

			auto frameEndTime = std::chrono::high_resolution_clock::now();
			double timeSinceStartMs = std::chrono::duration<double, std::milli>(frameEndTime - programStartTime).count();

			for (auto& enemy : enemies) {
				if (currentState == PLAY_CPU) {
					for (int i = 0; i < 2000; ++i) dummy += std::sin(i) * std::cos(i) * std::sqrt(enemy.x * enemy.y);
				}

				float dx = playerX - enemy.x;
				float dy = playerY - enemy.y;
				float dist = std::sqrt(dx*dx + dy*dy);

				if (dist > 0) {
					enemy.x += (dx / dist) * enemy.speed * deltaTime;
					enemy.y += (dy / dist) * enemy.speed * deltaTime;
				}

				if (dist < 35.0f) {
					if (timeSinceStartMs - lastHitTime > 300.0) {
						if (audioEnabled && hitSound) Mix_PlayChannel(-1, hitSound, 0);
						lastHitTime = timeSinceStartMs;
					}
				}

				SDL_Rect eRect = { (int)enemy.x, (int)enemy.y, 48, 48 };
				SDL_RenderCopy(renderer, texEnemy, nullptr, &eRect);
			}

			if (currentState == PLAY_RAM) {
				ramTestBuffer.assign(4000000, 0);
				for (size_t i = 0; i < ramTestBuffer.size(); i += 128) ramTestBuffer[i] = i;
				ramTestBuffer.clear();
			}

			if (currentState == PLAY_GPU && texParticle) {
				for (int i = 0; i < 4000; ++i) {
					SDL_Rect pRect = { rand() % SCREEN_WIDTH, rand() % SCREEN_HEIGHT, 16, 16 };
					SDL_RenderCopy(renderer, texParticle, nullptr, &pRect);
				}
			}

			if (texPlayer) {
				SDL_Rect pRect = { (int)playerX, (int)playerY, 48, 48 };
				SDL_RenderCopy(renderer, texPlayer, nullptr, &pRect);
			}

			int currentFPS = (deltaTime > 0) ? (int)(1.0 / deltaTime) : 0;
			std::string fpsText = "FPS: " + std::to_string(currentFPS);
			SDL_Color fpsColor = {255, 255, 0, 255};
			renderText(renderer, font, fpsText, 10, 10, fpsColor);

			double frameTimeMs = std::chrono::duration<double, std::milli>(frameEndTime - frameStartTime).count();

			if (currentState == PLAY_CPU) {
				csvCPU << timeSinceStartMs << "," << frameTimeMs << "," << playerX << "," << playerY << "," << enemies.size() << "\n";
			} else if (currentState == PLAY_RAM) {
				csvRAM << timeSinceStartMs << "," << frameTimeMs << "," << playerX << "," << playerY << "," << enemies.size() << "\n";
			} else if (currentState == PLAY_GPU) {
				csvGPU << timeSinceStartMs << "," << frameTimeMs << "," << playerX << "," << playerY << "," << enemies.size() << "\n";
			}
		}

		SDL_RenderPresent(renderer);

		auto loopEndTime = std::chrono::high_resolution_clock::now();
		deltaTime = std::chrono::duration<double>(loopEndTime - frameStartTime).count();
	}

	csvCPU.close();
	csvRAM.close();
	csvGPU.close();

	TTF_CloseFont(font);
	SDL_DestroyTexture(texBg);
	SDL_DestroyTexture(texPlayer);
	SDL_DestroyTexture(texEnemy);
	SDL_DestroyTexture(texParticle);
	SDL_DestroyTexture(texButton);
	if (audioEnabled) {
		if (bgMusic) Mix_FreeMusic(bgMusic);
		if (hitSound) Mix_FreeChunk(hitSound);
		Mix_CloseAudio();
	}
	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	TTF_Quit();
	IMG_Quit();
	SDL_Quit();
	return 0;
}
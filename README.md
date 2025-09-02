# Pebbo - Ollin Avatar Display

A tiny openFrameworks "tamagotchi" app that displays your Ollin avatar state on a small square display (like an Apple Watch). Pebbo reads avatar state from Supabase and maintains the 8-bit aesthetic while minimizing database/API usage through intelligent polling and HTTP caching.

## Features

- **8-bit Aesthetic**: Pixel-perfect sprite rendering with nearest-neighbor filtering
- **Smart Polling**: Adaptive polling with exponential backoff (2.5s to 15s)
- **HTTP Caching**: ETag support to minimize unnecessary downloads
- **Hot Reload**: Sprite updates without restart
- **Fallback Display**: Shows local sprite sheet at boot
- **Autostart**: systemd service for Raspberry Pi deployment

## Requirements

- openFrameworks 0.12.0+ (tested on Linux ARMv7)
- libcurl development libraries
- C++17 compiler
- Raspberry Pi (recommended) or Linux desktop

## Setup

### 1. Install Dependencies

```bash
# Ubuntu/Debian/Raspberry Pi OS
sudo apt-get update
sudo apt-get install libcurl4-openssl-dev

# Or for libcurl4-nss-dev if you prefer NSS
sudo apt-get install libcurl4-nss-dev
```

### 2. Build openFrameworks

```bash
# Clone and build openFrameworks
git clone https://github.com/openframeworks/openFrameworks.git
cd openFrameworks
./scripts/linux/download_libs.sh
./scripts/linux/compileOF.sh
```

### 3. Build Pebbo

```bash
# Navigate to your openFrameworks apps directory
cd openFrameworks/apps/myApps/

# Clone this repository
git clone <your-repo-url> ollin-avatar-pi
cd ollin-avatar-pi

# Build the project
make
```

### 4. Configure Environment

Set these environment variables before running:

```bash
export OLLIN_SUPABASE_REST_URL="https://YOUR-PROJECT.supabase.co/rest/v1/api.avatar_state?user_id=eq.USER_UUID&select=version,sprite_url,frame_w,frame_h,frames,fps&limit=1"
export OLLIN_SUPABASE_API_KEY="YOUR_SUPABASE_ANON_KEY"
export OLLIN_BEARER="Bearer YOUR_USER_JWT"  # Optional but recommended
```

### 5. Create Fallback Sprite

Place a sprite sheet in `data/fallback.png`:

- **4 frames**: 128x64 pixels (32x64 per frame)
- **6 frames**: 256x64 pixels (42x64 per frame)
- **8 frames**: 512x64 pixels (64x64 per frame)
- Use pixel art style for authentic 8-bit look

## Database Schema

Your Supabase `api.avatar_state` table should have:

```sql
CREATE TABLE api.avatar_state (
  id UUID PRIMARY KEY DEFAULT gen_random_uuid(),
  user_id UUID NOT NULL REFERENCES auth.users(id),
  version BIGINT NOT NULL DEFAULT 1,
  sprite_url TEXT NOT NULL,
  frame_w INTEGER NOT NULL DEFAULT 64,
  frame_h INTEGER NOT NULL DEFAULT 64,
  frames INTEGER NOT NULL DEFAULT 4,
  fps REAL NOT NULL DEFAULT 12.0,
  created_at TIMESTAMPTZ DEFAULT NOW(),
  updated_at TIMESTAMPTZ DEFAULT NOW()
);

-- Enable RLS
ALTER TABLE api.avatar_state ENABLE ROW LEVEL SECURITY;

-- Policy for users to see only their own avatar state
CREATE POLICY "Users can view own avatar state" ON api.avatar_state
  FOR SELECT USING (auth.uid() = user_id);
```

## Deployment

### Raspberry Pi Autostart

```bash
# Copy the systemd service
sudo cp systemd/ollin-avatar.service /etc/systemd/system/

# Edit the service file with your actual paths and credentials
sudo nano /etc/systemd/system/ollin-avatar.service

# Enable and start the service
sudo systemctl daemon-reload
sudo systemctl enable ollin-avatar.service
sudo systemctl start ollin-avatar.service

# Check status
sudo systemctl status ollin-avatar.service
```

### Manual Testing

```bash
# Set environment variables
export OLLIN_SUPABASE_REST_URL="..."
export OLLIN_SUPABASE_API_KEY="..."
export OLLIN_BEARER="..."

# Run the app
./bin/ollin-avatar-pi
```

## Architecture

- **Main Thread**: Rendering and animation
- **Background Thread**: HTTP polling with exponential backoff
- **Caching**: Local sprite files and ETag-based HTTP caching
- **Sprite System**: Hot-reloadable sprite sheets with metadata

## Performance Features

- **Adaptive Polling**: Starts at 2.5s, backs off to 15s max
- **Jitter**: Random delays prevent thundering herd
- **ETag Support**: 304 responses avoid unnecessary processing
- **Local Caching**: Sprites cached to disk
- **Minimal Payload**: Only fetches version and sprite metadata

## Troubleshooting

### Common Issues

1. **Sprite not loading**: Check `data/fallback.png` exists and is valid
2. **Network errors**: Verify Supabase credentials and network connectivity
3. **Build failures**: Ensure libcurl-dev is installed
4. **Service won't start**: Check paths in systemd service file

### Debug Mode

Add debug output by modifying `ofApp.cpp`:

```cpp
// In fetchStateIfChanged(), add:
ofLogNotice() << "HTTP Response: " << code << " - " << body;
```

## License

[Your License Here]

## Contributing

This is a companion app for the Ollin Expo app. For issues related to the avatar system, please refer to the main Ollin project.

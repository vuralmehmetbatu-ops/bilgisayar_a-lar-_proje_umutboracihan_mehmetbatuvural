# Deployment Guide - DosyaKutusu (FileShare Web Server)

## System Requirements
- Linux/macOS/BSD with C++17 compiler support
- CMake 3.16+

## Build for Production

### 1. Clone & Build
```bash
git clone <repo-url> fileshare
cd fileshare
mkdir -p build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

### 2. Verify Binary
```bash
ls -lh build/fileshare_web_server
./build/fileshare_web_server --help 2>&1 || echo "Ready"
```

## Deployment

### Option A: Manual Startup
```bash
cd /opt/fileshare  # or your deployment directory
./build/fileshare_web_server 8080 ./web_data
```

**Parameters:**
- `8080` - Port to listen on (default: 8080)
- `./web_data` - Data directory path (default: web_data)

### Option B: Using systemd (Linux)

Create `/etc/systemd/system/fileshare.service`:
```ini
[Unit]
Description=DosyaKutusu Web File Share Server
After=network.target

[Service]
Type=simple
User=www-data
WorkingDirectory=/opt/fileshare
ExecStart=/opt/fileshare/build/fileshare_web_server 8080 /var/lib/fileshare
Restart=on-failure
RestartSec=10

# Graceful shutdown
KillMode=mixed
KillSignal=SIGTERM
TimeoutStopSec=30

# Security
NoNewPrivileges=true
PrivateTmp=true
ProtectSystem=strict
ProtectHome=true
ReadWritePaths=/var/lib/fileshare

[Install]
WantedBy=multi-user.target
```

Enable & start:
```bash
sudo systemctl daemon-reload
sudo systemctl enable fileshare
sudo systemctl start fileshare
sudo systemctl status fileshare
```

### Option C: Docker
Create `Dockerfile`:
```dockerfile
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y build-essential cmake git && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY . .
RUN mkdir -p build && cd build && cmake -DCMAKE_BUILD_TYPE=Release .. && make -j4
RUN mkdir -p /data
EXPOSE 8080
CMD ["./build/fileshare_web_server", "8080", "/data"]
```

Build & run:
```bash
docker build -t fileshare .
docker run -d --name fileshare -p 8080:8080 -v fileshare_data:/data fileshare
```

## Production Configuration

### Reverse Proxy (Nginx Example)
```nginx
upstream fileshare {
    server 127.0.0.1:8080;
}

server {
    listen 80;
    server_name share.example.com;

    location / {
        proxy_pass http://fileshare;
        proxy_set_header Host $host;
        proxy_set_header X-Real-IP $remote_addr;
        proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
        proxy_set_header X-Forwarded-Proto $scheme;
        
        # WebSocket & streaming support
        proxy_http_version 1.1;
        proxy_buffering off;
    }
}
```

### SSL/TLS (Recommended for production)
```bash
# Using Let's Encrypt with Certbot
sudo certbot certonly --standalone -d share.example.com
```

Update Nginx:
```nginx
listen 443 ssl http2;
ssl_certificate /etc/letsencrypt/live/share.example.com/fullchain.pem;
ssl_certificate_key /etc/letsencrypt/live/share.example.com/privkey.pem;
```

## Data Directory Structure

The server creates and manages:
```
web_data/
├── users.db          # User accounts (username:hash:role)
├── files.db          # File metadata (filename:owner:size)
└── storage/          # File storage directory
    ├── document.pdf
    ├── image.jpg
    └── archive.zip
```

Default users (can be changed via API):
- Username: `admin` / Password: `admin123` (admin role)
- Username: `demo` / Password: `demo123` (user role)

## Monitoring

### Check Server Status
```bash
curl http://localhost:8080/
```

### View Logs (systemd)
```bash
sudo journalctl -u fileshare -f
```

### Check Port Usage
```bash
lsof -iTCP:8080 -sTCP:LISTEN
```

## Graceful Shutdown
The server handles SIGINT (Ctrl+C) and SIGTERM for clean shutdown:
- Closes listen socket
- Existing connections complete normally
- Flushes all data to disk
- Exits cleanly

```bash
# Send graceful shutdown
kill -TERM <pid>
# or
systemctl stop fileshare
```

## Security Best Practices

1. **Firewall**: Restrict port 8080 to trusted networks
2. **HTTPS**: Always use reverse proxy with SSL/TLS
3. **Authentication**: Change default admin password immediately
4. **Backups**: Regularly backup `web_data/` directory
5. **User Isolation**: Run service with dedicated non-root user
6. **File Size Limits**: Implement upload limits at reverse proxy level
7. **Rate Limiting**: Use Nginx/HAProxy for rate limiting

## Troubleshooting

### Port Already in Use
```bash
# Kill process using port 8080
sudo lsof -ti:8080 | xargs kill -9
```

### Permission Denied
```bash
# Ensure write permissions for data directory
sudo chown www-data:www-data /var/lib/fileshare
sudo chmod 750 /var/lib/fileshare
```

### High Memory Usage
- Check active connections: `netstat -an | grep 8080`
- Implement connection limits in reverse proxy
- Monitor upload file sizes

## Performance Tuning

### For High Traffic
1. Use Nginx as reverse proxy with load balancing
2. Run multiple instances behind HAProxy
3. Implement caching headers for static content
4. Use CDN for file distribution

### Increase System Limits
```bash
# Edit /etc/security/limits.conf
www-data soft nofile 65536
www-data hard nofile 65536
```

## Version & Support

- **Project**: BIL314 - Computer Networks Course Project
- **Author**: Team Assignment
- **License**: Educational Use Only
- **Last Updated**: April 2026

---

For issues or contributions, refer to the main README.md

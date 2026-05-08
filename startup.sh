#!/bin/bash
# Startup script for DosyaKutusu Web File Share Server

set -e

# Resolve script directory so command works from any current directory
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$SCRIPT_DIR"

# Configuration
PORT="${PORT:-8080}"
DATA_DIR="${DATA_DIR:-./web_data}"
LOG_FILE="${LOG_FILE:-./fileshare.log}"
BINARY="$PROJECT_ROOT/build/fileshare_web_server"
BUILD_DIR="$PROJECT_ROOT/build"
DEFAULT_DATA_DIR="$PROJECT_ROOT/web_data"
DEFAULT_LOG_FILE="$PROJECT_ROOT/fileshare.log"

if [[ "$DATA_DIR" == "./web_data" ]]; then
    DATA_DIR="$DEFAULT_DATA_DIR"
fi

if [[ "$LOG_FILE" == "./fileshare.log" ]]; then
    LOG_FILE="$DEFAULT_LOG_FILE"
fi

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Functions
log_info() {
    echo -e "${GREEN}[INFO]${NC} $1"
}

log_error() {
    echo -e "${RED}[ERROR]${NC} $1" >&2
}

log_warn() {
    echo -e "${YELLOW}[WARN]${NC} $1"
}

print_usage() {
    cat <<EOF
Usage: ./startup.sh [OPTIONS]

Options:
    -p, --port PORT         Port to listen on (default: 8080)
    -d, --data DIR          Data directory path (default: <project>/web_data)
    -l, --log FILE          Log file path (default: <project>/fileshare.log)
    -b, --build             Rebuild binary before starting
    -h, --help              Show this help message

Environment Variables:
    PORT                    Port to listen on
    DATA_DIR                Data directory path
    LOG_FILE                Log file path

Examples:
    ./startup.sh                          # Start on default port 8080
    ./startup.sh -p 3000 -d /data/share   # Custom port and data directory
    PORT=9000 DATA_DIR=/opt/data ./startup.sh  # Using env vars
    ./startup.sh --build                  # Rebuild and start

EOF
}

check_dependency() {
    local cmd="$1"
    local label="$2"
    if ! command -v "$cmd" >/dev/null 2>&1; then
        log_error "$label is required but not installed."
        exit 1
    fi
}

# Parse arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        -p|--port)
            PORT="$2"
            shift 2
            ;;
        -d|--data)
            DATA_DIR="$2"
            shift 2
            ;;
        -l|--log)
            LOG_FILE="$2"
            shift 2
            ;;
        -b|--build)
            BUILD=true
            shift
            ;;
        -h|--help)
            print_usage
            exit 0
            ;;
        *)
            log_error "Unknown option: $1"
            print_usage
            exit 1
            ;;
    esac
done

# Check if binary exists and build if needed
if [ ! -f "$BINARY" ] || [ "$BUILD" = true ]; then
    check_dependency cmake "CMake"
    check_dependency c++ "C++ compiler"
    log_info "Building project..."
    mkdir -p "$BUILD_DIR"
    cd "$BUILD_DIR"
    cmake -DCMAKE_BUILD_TYPE=Release .. || {
        log_error "CMake configuration failed"
        exit 1
    }
    cmake --build . -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1) || {
        log_error "Build failed"
        exit 1
    }
    cd "$PROJECT_ROOT"
    log_info "Build completed successfully"
fi

# Verify binary exists
if [ ! -f "$BINARY" ]; then
    log_error "Binary not found: $BINARY"
    log_error "Run with --build flag to compile: ./startup.sh --build"
    exit 1
fi

# Create data directory if it doesn't exist
mkdir -p "$DATA_DIR" || {
    log_error "Failed to create data directory: $DATA_DIR"
    exit 1
}

# Check if port is available (Unix-like systems)
if command -v lsof &> /dev/null; then
    if lsof -Pi :$PORT -sTCP:LISTEN -t >/dev/null 2>&1; then
        log_error "Port $PORT is already in use"
        log_warn "Use 'lsof -iTCP:$PORT -sTCP:LISTEN' to find the process"
        exit 1
    fi
fi

# Display startup information
log_info "========================================"
log_info "DosyaKutusu Web File Share Server"
log_info "========================================"
log_info "Port:         $PORT"
log_info "Data Dir:     $DATA_DIR"
log_info "Log File:     $LOG_FILE"
log_info "Binary:       $BINARY"
log_info "========================================"
log_info "Startup options:"
log_info "  - Ctrl+C to stop server gracefully"
log_info "  - Server will close gracefully and flush data"
log_info "========================================"
log_info ""

# Start the server
log_info "Starting server..."

# Create/reset log file
: > "$LOG_FILE"

# Start server and redirect output to log and console
"$BINARY" "$PORT" "$DATA_DIR" 2>&1 | tee -a "$LOG_FILE"

log_info "Server stopped"
log_info "Log saved to: $LOG_FILE"

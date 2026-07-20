import pty
import os
import sys
import select
import time

def read_until(fd, pattern, timeout=5):
    start = time.time()
    buf = ""
    while True:
        if time.time() - start > timeout:
            return False, buf
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            data = os.read(fd, 1024).decode('utf-8', errors='replace')
            buf += data
            if pattern in buf:
                return True, buf

def run_tests():
    print("Testing Blind Corner: Pausing during user input timeout...")
    master, slave = pty.openpty()
    pid = os.fork()
    
    if pid == 0:
        os.setsid()
        os.dup2(slave, 0)
        os.dup2(slave, 1)
        os.dup2(slave, 2)
        os.close(slave)
        os.close(master)
        os.execv("./sim_final/simon_sim_bin", ["./sim_final/simon_sim_bin"])
    else:
        os.close(slave)
        try:
            ok, buf = read_until(master, "Controles:")
            os.write(master, b's') # Start
            
            ok, buf = read_until(master, "TU TURNO", timeout=5)
            assert ok, "Failed to display Level 1."
            
            print("Level 1 started. Game is waiting for input (Timeout is 3s).")
            print("Pressing PAUSE immediately...")
            os.write(master, b'p')
            ok, buf = read_until(master, "[PAUSA ACTIVADA]")
            
            print("Game is paused. Waiting 4 seconds (longer than the 3s timeout)...")
            time.sleep(4)
            
            print("Unpausing the game...")
            os.write(master, b'p')
            ok, buf = read_until(master, "[PAUSA DESACTIVADA]")
            
            # Check if game over happens immediately due to hidden timeout
            # We must check the buf returned by the unpause step as well, because it might have swallowed it!
            if "TIMEOUT" in buf:
                ok2, buf2 = True, buf
            else:
                ok2, buf2 = read_until(master, "TIMEOUT", timeout=2)
                
            if ok2:
                print("BUG FOUND: The timeout kept ticking in the background while the game was paused! You lost while paused.")
                sys.exit(1)
            else:
                print("SUCCESS: The timeout was safely suspended during the pause.")
                os.write(master, b'q')
                sys.exit(0)
            
        except Exception as e:
            print(f"TEST FAILED: {e}")
            os.write(master, b'q')
            sys.exit(1)
        finally:
            os.waitpid(pid, 0)

if __name__ == "__main__":
    run_tests()

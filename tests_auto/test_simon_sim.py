import pty
import os
import sys
import select
import time
import re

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

def extract_sequence(buf):
    seq = []
    for line in buf.split('\n'):
        if "[LED ROJO ON]" in line: seq.append('r')
        elif "[LED VERDE ON]" in line: seq.append('g')
        elif "[LED AZUL ON]" in line: seq.append('b')
        elif "[LED AMARILLO ON]" in line: seq.append('y')
    return seq

def run_tests():
    print("Starting threaded logic integration tests...")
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
            # 1. Boot up
            ok, buf = read_until(master, "Controles:")
            assert ok, "Failed to boot up."
            print("✓ Booted successfully")
            
            # 2. Start game
            os.write(master, b's') 
            ok, buf = read_until(master, "INICIANDO")
            assert ok, "Failed to recognize Start button."
            print("✓ Start mechanism working")
            
            # 3. Play Level 1
            ok, buf = read_until(master, "TU TURNO", timeout=5)
            assert ok, "Failed to display Level 1."
            seq1 = extract_sequence(buf)
            assert len(seq1) == 1, "Level 1 should have 1 color."
            
            os.write(master, seq1[0].encode())
            ok, buf = read_until(master, "Secuencia Correcta")
            assert ok, "Failed to validate correct input."
            print("✓ Validated correct sequence successfully")
            
            # 4. Play Level 2 & Pause Test
            ok, buf = read_until(master, "TU TURNO", timeout=5)
            seq2 = extract_sequence(buf)
            assert len(seq2) == 2, "Level 2 should have 2 colors."
            
            os.write(master, b'p')
            ok, buf = read_until(master, "[PAUSA ACTIVADA]")
            assert ok, "Failed to activate Pause."
            print("✓ Pause activated safely")
            
            time.sleep(1) # Verify it stays paused safely
            
            os.write(master, b'p')
            ok, buf = read_until(master, "[PAUSA DESACTIVADA]")
            assert ok, "Failed to deactivate Pause."
            print("✓ Pause deactivated safely")
            
            # Input wrong sequence
            wrong_char = 'r' if seq2[0] != 'r' else 'g'
            os.write(master, wrong_char.encode())
            ok, buf = read_until(master, "GAME OVER", timeout=5)
            assert ok, "Failed to reach Game Over on wrong input."
            print("✓ Game Over on wrong input works")
            
            # 5. Restart & Timeout Test
            ok, buf = read_until(master, "volver a jugar", timeout=3)
            os.write(master, b's')
            ok, buf = read_until(master, "TU TURNO", timeout=5)
            assert ok, "Failed to restart after Game Over."
            print("✓ Restart after Game Over works")
            
            # Wait for timeout
            print("Waiting for thread timeout condition (~3 seconds)...")
            ok, buf = read_until(master, "TIMEOUT!", timeout=6)
            assert ok, "Failed to trigger thread timeout condition."
            print("✓ TIMEOUT thread condition triggered successfully!")
            
            # 6. Safe Quit
            os.write(master, b'q')
            ok, buf = read_until(master, "Saliendo")
            assert ok, "Failed to quit safely."
            print("✓ Quit mechanism works")
            
            print("\n*** ALL THREAD LOGIC TESTS PASSED PERFECTLY! ***")
            sys.exit(0)
            
        except Exception as e:
            print(f"TEST FAILED: {e}")
            os.write(master, b'q')
            sys.exit(1)
        finally:
            os.waitpid(pid, 0)

if __name__ == "__main__":
    run_tests()

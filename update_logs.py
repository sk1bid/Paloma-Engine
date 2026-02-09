import subprocess
import json
import os
import glob

def main():
    # 1. Находим последнюю папку с результатами (xcresult) в DerivedData
    dd_path = os.path.expanduser("~/Library/Developer/Xcode/DerivedData")
    pattern = os.path.join(dd_path, "Paloma_Engine-*", "Logs", "Launch", "*.xcresult")
    results = glob.glob(pattern)
    if not results:
        return
    
    latest_result = max(results, key=os.path.getmtime)
    
    try:
        # 2. Получаем ID лога консоли
        cmd_root = ["xcrun", "xcresulttool", "get", "object", "--legacy", "--path", latest_result, "--format", "json"]
        root_json = json.loads(subprocess.check_output(cmd_root))
        
        log_id = root_json['actions']['_values'][0]['actionResult']['consoleLogRef']['id']['_value']
        
        # 3. Вытаскиваем сам лог
        cmd_log = ["xcrun", "xcresulttool", "get", "object", "--legacy", "--path", latest_result, "--id", log_id, "--format", "json"]
        log_json = json.loads(subprocess.check_output(cmd_log))
        
        # 4. Сохраняем в файл app_run.log в корне проекта
        # Скрипт запускается из корня проекта, поэтому путь относительный
        with open("app_run.log", "w") as f:
            for item in log_json.get('items', {}).get('_values', []):
                if 'content' in item:
                    f.write(item['content']['_value'])
                    
    except Exception as e:
        with open("app_run.log", "a") as f:
            f.write(f"\n[Error updating logs: {str(e)}]\n")

if __name__ == "__main__":
    main()

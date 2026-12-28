import re
from pathlib import Path

Import("env")

secrets_file = Path(env["PROJECT_DIR"]) / "secrets.yaml"

def read_secret(text, key):
    match = re.search(rf'^\s*{re.escape(key)}\s*:\s*"?([^"\r\n#]+)"?', text, re.MULTILINE)
    return match.group(1).strip() if match else None

if secrets_file.exists():
    text = secrets_file.read_text(encoding="utf-8")
    wifi_ssid = read_secret(text, "wifi_ssid")
    wifi_password = read_secret(text, "wifi_password")
    ap_password = read_secret(text, "esp_pwd")
    web_username = read_secret(text, "esp_user")
    if not web_username or len(web_username.encode("utf-8")) > 63 or any(c in web_username for c in ":\r\n"):
        raise ValueError("secrets.yaml: esp_user muss 1 bis 63 Bytes ohne Doppelpunkt/Zeilenumbruch enthalten.")
    if not ap_password or not 8 <= len(ap_password) <= 63:
        raise ValueError("secrets.yaml: esp_pwd muss 8 bis 63 Zeichen enthalten.")
    ota_password = read_secret(text, "ota_pwd")
    mqtt_broker = read_secret(text, "mqtt_broker")
    mqtt_user = read_secret(text, "mqtt_usr")
    mqtt_password = read_secret(text, "mqtt_pwd")

    defines = []
    defines.append(("WEB_USERNAME", f'\\"{web_username}\\"'))
    defines.append(("AP_PASSWORD", f'\\"{ap_password}\\"'))
    if wifi_ssid:
        defines.append(("WIFI_SSID", f'\\"{wifi_ssid}\\"'))
    if wifi_password:
        defines.append(("WIFI_PASSWORD", f'\\"{wifi_password}\\"'))
    if ota_password:
        defines.append(("OTA_PASSWORD", f'\\"{ota_password}\\"'))
        if env.GetProjectOption("upload_protocol") == "espota":
            env.Append(UPLOAD_FLAGS=[f"--auth={ota_password}"])
    if mqtt_broker:
        defines.append(("MQTT_BROKER", f'\\"{mqtt_broker}\\"'))
    if mqtt_user:
        defines.append(("MQTT_USER", f'\\"{mqtt_user}\\"'))
    if mqtt_password:
        defines.append(("MQTT_PASSWORD", f'\\"{mqtt_password}\\"'))

    if defines:
        env.Append(CPPDEFINES=defines)

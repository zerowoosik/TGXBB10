# TGXBB10 VPS 푸시 서버 배포 가이드 (Codex용)

이 문서는 사용자의 VPS에 TGXBB10 푸시 릴레이(`server/tgxbb10_pushd.py`)를
배포하고, BB10 기기의 헤드리스 데몬까지 연결하는 전 과정을 담는다.
Codex가 VPS에 SSH로 접속해 그대로 실행할 수 있도록 명령 단위로 쓴다.

## 아키텍처

```text
Telegram (registerDevice deviceTokenSimplePush)
  → PUT https://<vps>/tgxbb10/simple-push/<device-id>   (텔레그램이 보내는 wake)
      → tgxbb10_pushd.py (SQLite 큐)
          → GET /tgxbb10/device/<device-id>  (BB10이 long-poll로 수신)
              ├─ 앱이 켜져 있으면: 앱 내 QNetworkAccessManager long-poll
              └─ 앱이 꺼져 있으면: tdlib_wrapper --push-daemon (헤드리스)
```

서버는 Python3 표준 라이브러리만 사용한다(pip 불필요). 텔레그램 메시지
내용은 서버를 절대 거치지 않고, "깨워라"라는 신호만 중계한다.

## 1. 서버 설치 (VPS, root 기준)

```bash
mkdir -p /opt/tgxbb10-pushd /etc/tgxbb10-pushd /var/lib/tgxbb10-pushd
# 리포지토리 server/ 디렉터리의 파일을 복사
cp tgxbb10_pushd.py /opt/tgxbb10-pushd/
cp tgxbb10-pushd.service /etc/systemd/system/
cp config.env.example /etc/tgxbb10-pushd/config.env
```

`/etc/tgxbb10-pushd/config.env` 필수 항목:

```bash
TGXBB10_PUSH_BIND=0.0.0.0          # 공인 접근 필요 (또는 리버스 프록시 뒤 127.0.0.1)
TGXBB10_PUSH_PORT=8443
TGXBB10_PUSH_DB=/var/lib/tgxbb10-pushd/pushd.sqlite3
TGXBB10_PUSH_ADMIN_TOKEN=<openssl rand -hex 32 로 생성>
# TGXBB10_PUSH_POLL_HOLD_SECONDS=240   # long-poll 유지 시간(기본 240)
```

```bash
systemctl daemon-reload
systemctl enable --now tgxbb10-pushd
curl -s http://127.0.0.1:8443/healthz   # {"status":"ok",...} 확인
```

셀프테스트(페어링→wake→ack 전 과정, 21케이스):

```bash
cd server && ./selftest.sh http://127.0.0.1:8443 <admin-token>
```

### TLS 주의

- **앱(UI)**: `https://` 로 long-poll 하므로 리버스 프록시(nginx/caddy)로
  TLS를 붙이는 것을 권장. BB10의 TLS 스택이 오래되어 TLS1.2 + RSA 계열
  cipher를 열어둬야 한다.
- **헤드리스 데몬**: 현재 **plain `http://` 전용**이다 (기기 데몬은 Qt/TLS
  없이 POSIX 소켓만 사용). 두 가지 선택지:
  1. 서버를 그냥 HTTP로 노출 (전송 내용이 wake 신호뿐이고 HMAC 서명이
     있으므로 위험도는 낮다. 단, device_secret 자체는 페어링 때 한 번
     전송되므로 페어링만큼은 TLS 경유 권장)
  2. 데몬용 plain-HTTP 포트를 별도로 열어 방화벽에서 기기 IP만 허용

## 2. 기기 페어링 (관리자 → 앱)

```bash
# 1) 관리자 토큰으로 디바이스 + 페어링 코드 생성
curl -s -X POST -H "Authorization: Bearer <admin-token>" \
  http://<vps>:8443/tgxbb10/admin/devices
# → {"device_id":"...", "pairing_code":"...", ...}
```

앱에서: 설정 → 알림 → "개인 VPS 푸시" 선택 → URL 팝업에 서버 주소 입력
→ 페어링 코드 입력 UI(앱 내 설정 화면의 페어링 항목)에서 위 코드 입력.
페어링이 완료되면 앱이 `device_id`/`device_secret`/`wake_websocket_url`을
저장하고, wake 채널을 시작하면서 헤드리스 데몬용 설정 파일도 자동으로
내보낸다: `/accounts/1000/shared/misc/TGXBB10/push_daemon.conf`

## 3. Telegram → 서버 연결

앱이 `registerDevice(deviceTokenSimplePush, endpoint)`로 텔레그램에
`https://<vps>:8443/tgxbb10/simple-push/<device-id>` 를 등록한다(앱이 자동
수행). 이후 다른 기기에서 메시지가 오면 텔레그램 서버가 이 URL로 PUT을
보낸다.

수동 테스트:

```bash
curl -s -X PUT --data 'version=1' \
  http://<vps>:8443/tgxbb10/simple-push/<device-id>
# → 200 accepted. 이 순간 기기의 long-poll이 즉시 응답을 받아야 한다.
```

## 4. 헤드리스 데몬 (앱이 꺼져 있어도 알림)

빌드 산출물 `gcc9-runtime/tdlib_wrapper`에 `--push-daemon` 모드가 있다.

- 설정: `/accounts/1000/shared/misc/TGXBB10/push_daemon.conf`
  (앱이 wake 채널 시작 시 자동 생성; `url=` `device_id=` `secret=` 필수,
  `launch_app=1` + `launch_dname=<앱 dname>` 이면 wake 수신 시 앱 실행)
- **주의**: `url=`은 `http://` 여야 한다. 앱이 https URL을 http로 바꿔
  기록하므로, 서버가 TLS 전용이면 데몬용 HTTP 포트를 따로 열고 conf의
  url을 수동으로 수정할 것.
- 시작(루팅 기기, Windows 노드에서):

```powershell
& C:\bb10dev\bb10ssh\putty\PSCP.EXE -batch -scp -i C:\bb10dev\bb10ssh\private.ppk `
  tools\device\start_push_daemon.sh root@169.254.0.1:/accounts/1000/shared/misc/TGXBB10/
& C:\bb10dev\bb10ssh\putty\PLINK.EXE -batch -ssh root@169.254.0.1 -i C:\bb10dev\bb10ssh\private.ppk `
  "sh /accounts/1000/shared/misc/TGXBB10/start_push_daemon.sh"
```

- 로그: `/accounts/1000/shared/misc/TGXBB10/push_daemon.log`
- 수신 payload 스풀: `push_daemon_events.jsonl` (앱이 다음 실행 때 읽도록 남김)

### 데몬의 알림 표시 한계 (실험 단계 — 검증 필요)

BB10 Hub 알림은 정식으로는 앱 컨텍스트의 `bb::platform::Notification`
API를 통해서만 게시된다. 데몬은 아래 3단계를 시도한다:

1. `/pps/services/notify/control` 로 raw PPS 알림 기록 — **기기에서 동작
   여부 미검증** (과거 앱 컨텍스트에서 raw PPS는 무시됐음)
2. 스풀 파일 기록 (항상 동작)
3. `launch_app=1`인 경우 `/pps/services/launcher/control` 로 앱 실행
   (동작 확인된 rooted 기법) → 앱이 부팅하며 정식 알림/동기화 수행

즉 현재 보장되는 것은 "앱이 꺼져 있어도 wake를 놓치지 않고, 필요하면
앱을 자동으로 깨운다"까지다. 1번(순수 데몬 Hub 알림)은 기기에서 pps
포맷을 확인해가며 다듬어야 한다. 부팅 자동시작도 미구현: 루팅 기기의
init 후킹이 기기별로 달라, 현재는 재부팅 후 start_push_daemon.sh를 다시
실행해야 한다.

## 5. 문제 해결

| 증상 | 확인 |
|---|---|
| 데몬 poll failed status=0 | conf url이 http:// 인지, VPS 방화벽, `getaddrinfo` 실패(호스트명 → IP로 교체) |
| 401 invalid signature | 기기 시계 오차(±300s), secret 불일치(재페어링) |
| wake가 안 옴 | `curl PUT simple-push`로 수동 주입 → 오면 텔레그램 등록 문제(`registerDevice` 로그 확인), 안 오면 서버 큐/장치 상태(admin API) |
| 앱과 데몬 동시 실행 | 서버는 최신 poll 하나만 유지 — 앱 실행 중이면 데몬 poll이 밀려날 수 있다. 데몬은 재시도하므로 무해 |

## 참고 파일

- `server/tgxbb10_pushd.py` — 서버 전체 (엔드포인트/DB/큐/레이트리밋)
- `server/README.md` — 프로토콜 상세 (HMAC 규약, flat-JSON 규칙)
- `src/app_push.cpp` — 클라이언트 wire format의 원본 (`addWakeAuthHeaders`)
- `src/tdlib_wrapper.cpp` `namespace pushdaemon` — 헤드리스 데몬 구현
- `tools/device/start_push_daemon.sh` — 기기측 시작 스크립트

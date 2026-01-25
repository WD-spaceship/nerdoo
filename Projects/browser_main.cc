#include <iostream>
#include <string>
#include <sys/socket.h>  // 소켓 생성과 연결을 위한 핵심 도구
#include <netinet/in.h> // 인터넷 주소 체계(IPv4)와 TCP 설정을 위한 도구
#include <arpa/inet.h>  // 컴퓨터용 주소를 사람이 읽는 주소로 바꾸는 변환기
#include <unistd.h>     // 통신을 마친 소켓을 닫는 '종료' 버튼 역할
#include <netdb.h>      // 도메인 주소(naver.com)를 IP로 찾아주는 '전화번호부'

// URL을 분석하여 host와 path를 나누는 구조체
struct ParsedURL {
    std::string host;
    std::string path;
};

// 태그를 제외한 텍스트만 추출하여 출력하는 함수
void show(const std::string& response) {
    // 1. HTTP 헤더와 바디(HTML) 분리
    // HTTP 규격상 헤더와 바디는 \r\n\r\n으로 구분됩니다.
    size_t body_pos = response.find("\r\n\r\n");
    std::string html_content;

    if (body_pos != std::string::npos) {
        html_content = response.substr(body_pos + 4);
    } else {
        html_content = response; // 헤더를 못 찾은 경우 전체 사용
    }

    // 2. HTML 태그 제거 및 순수 텍스트 추출
    std::string text_only = "";
    bool is_tag = false;

    for (char c : html_content) {
        if (c == '<') {
            is_tag = true;  // 태그 시작
        } else if (c == '>') {
            is_tag = false; // 태그 종료
            continue;
        }

        if (!is_tag) {
            text_only += c;
        }
    }

    // 3. 최종 결과 출력
    std::cout << "\n--- [브라우저 화면 출력] ---\n" << std::endl;
    std::cout << text_only << std::endl;
    std::cout << "\n---------------------------\n" << std::endl;
}

void request(const ParsedURL& info) {
    // 1. 소켓 생성 (IPv4, TCP)
    int sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == -1) {
        std::cerr << "에러: 소켓 생성 실패" << std::endl;
        return;
    }

    // 2. DNS 조회 (파이썬이 connect 내부에서 자동으로 해주는 부분)
    // 도메인 주소(host)를 입력받아 IP 정보가 담긴 구조체를 가져옵니다.
    struct hostent* server = gethostbyname(info.host.c_str());
    if (server == nullptr) {
        std::cerr << "에러: 해당 호스트를 찾을 수 없습니다: " << info.host << std::endl;
        close(sock);
        return;
    }

    // 3. 서버 주소 구조체(sockaddr_in) 설정
    struct sockaddr_in server_addr;
    // 구조체 초기화 (0으로 채우기)
    for(int i = 0; i < sizeof(server_addr); i++) ((char*)&server_addr)[i] = 0;

    server_addr.sin_family = AF_INET;   // IPv4 설정
    server_addr.sin_port = htons(80);  // 80번 포트 (Network Byte Order로 변환)

    // DNS로 알아낸 IP 주소를 구조체에 복사
    for(int i = 0; i < server->h_length; i++) {
        ((char*)&server_addr.sin_addr.s_addr)[i] = server->h_addr[i];
    }

    // 4. 서버 연결 (Connect)
    std::cout << info.host << "(IP: " << inet_ntoa(*(struct in_addr*)server->h_addr)
              << ") 서버의 80포트로 연결을 시도합니다..." << std::endl;

    if (connect(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "에러: 연결 실패!" << std::endl;
        close(sock);
        return;
    }

    std::cout << "성공: " << info.host << " 서버와 연결되었습니다." << std::endl;

    std::string request_msg = "GET " + info.path + " HTTP/1.0\r\n";
    request_msg += "Host: " + info.host + "\r\n";
    request_msg += "\r\n"; // 헤더의 끝을 알리는 빈 줄

    ssize_t sent_bytes = send(sock, request_msg.c_str(), request_msg.length(), 0);

    if (sent_bytes < 0) {
        std::cerr << "데이터 전송 실패!" << std::endl;
    } else {
        std::cout << ">> 요청 메시지 전송 완료 (" << sent_bytes << " bytes)" << std::endl;
    }

    std::cout << ">> 서버의 응답을 기다리는 중..." << std::endl;

    char buffer[4096]; // 데이터를 담을 4KB 크기의 바구니
    std::string response = "";
    ssize_t bytes_received;

    // recv 함수는 읽은 바이트 수를 반환합니다.
    // 0이 반환될 때까지(서버가 연결을 끊을 때까지) 계속 읽습니다.
    while ((bytes_received = recv(sock, buffer, sizeof(buffer) - 1, 0)) > 0) {
        buffer[bytes_received] = '\0'; // 문자열 끝 표시
        response += buffer;            // 받은 데이터를 전체 응답 문자열에 추가
    }

    if (bytes_received < 0) {
        std::cerr << "데이터 수신 중 에러 발생!" << std::endl;
    }

    // 실습을 위해 연결 확인 후 소켓 닫기
    close(sock);

    show(response);
}

ParsedURL parse(std::string url) {
    ParsedURL result;
    std::string prefix = "http://";

    // 1. 프로토콜 제거
    if (url.substr(0, prefix.size()) == prefix) {
        url = url.substr(prefix.size());
    }

    // 2. 호스트와 경로 분리
    size_t pos = url.find('/');
    if (pos != std::string::npos) {
        result.host = url.substr(0, pos);
        result.path = url.substr(pos);
    } else {
        result.host = url;
        result.path = "/"; // 경로가 없으면 기본값 설정
    }
    return result;
}

int main() {
    std::string input_url;
    std::cout << "접속할 HTTP URL을 입력하세요: ";
    std::cin >> input_url;

    ParsedURL info = parse(input_url);

    std::cout << "분석된 호스트: " << info.host << std::endl;
    std::cout << "분석된 경로: " << info.path << std::endl;

    // 이후 이 정보를 소켓 함수들에 전달하게 됩니다.
    request(info);
    return 0;
}


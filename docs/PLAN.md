# DataMonitor — 구현 계획

## 개요

`lib/persistence/DataStore`(JSON 파일 기반 범용 CRUD)를 통해 세 가지 도메인 데이터(시료·주문·생산)를
콘솔에서 실시간으로 조회할 수 있는 관리자 도구 POC.

실제 MVC 코드는 외부에서 작성되어 통합될 예정이므로, 이 모듈은 **DataStore → 타입화된 도메인 쿼리**
변환 어댑터 역할에 집중한다. `src/monitor/` 폴더 단위로 이식 가능하도록 독립 CMake 타겟으로 구성한다.

`lib/dummy_generator`가 시드 데이터(samples.json / orders.json / productions.json)를 생성하며,
`monitor`는 해당 파일을 읽어 콘솔에 표시한다.

---

## 전체 프로젝트 구조

```
DataMonitor/
├── lib/
│   ├── json/                        # JSON 파싱·직렬화 라이브러리
│   ├── persistence/                 # DataStore (범용 JSON CRUD)
│   │   └── DATA_SCHEMA.md           # 도메인 필드 규약
│   └── dummy_generator/             # 더미 데이터 생성기
│       ├── GENERATION_RULES.md      # 필드별 생성 규칙 명세
│       ├── dummy_generator.hpp
│       └── dummy_generator.cpp
├── src/
│   ├── main.cpp                     # 진입점
│   └── monitor/                     # 이식 단위 (폴더 전체)
│       ├── CMakeLists.txt
│       ├── domain/types.hpp
│       ├── repository/
│       └── ui/
└── docs/
    └── PLAN.md
```

---

## CMake 연동 구조

### 의존 관계

```
json_lib  ←──  persistence  ←──  dummy_generator
                    ↑
               monitor_lib
                    ↑
              DataMonitor (실행파일)  ──►  dummy_generator
```

### 루트 `CMakeLists.txt`

```cmake
add_subdirectory(lib/json)
add_subdirectory(lib/persistence)
add_subdirectory(lib/dummy_generator)   # 신규
add_subdirectory(src/monitor)

add_executable(DataMonitor src/main.cpp)
target_link_libraries(DataMonitor PRIVATE monitor_lib dummy_generator)
```

### `src/monitor/CMakeLists.txt`

```cmake
add_library(monitor_lib STATIC
    repository/sample_repository.cpp
    repository/order_repository.cpp
    repository/production_repository.cpp
    ui/table_printer.cpp
    ui/app.cpp
)
target_include_directories(monitor_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(monitor_lib PUBLIC persistence)
```

---

## 도메인 타입 (`domain/types.hpp`)

DATA_SCHEMA.md 및 GENERATION_RULES.md 기준.

### Sample

| 필드 | C++ 타입 | 비고 |
|------|----------|------|
| `id` | `int64_t` | DataStore 내부 키 |
| `sample_id` | `std::string` | 형식: `S-001` (N<1000이면 3자리 패딩) |
| `sample_name` | `std::string` | `{소재} {웨이퍼유형} - {사이즈}` |
| `avg_production_time` | `double` | 단위: min/ea |
| `yield_rate` | `double` | 0.70 ~ 0.99, N(0.90, 0.07) |
| `current_stock` | `int64_t` | 50 ~ 500 (균등) |

### Order

| 필드 | C++ 타입 | 비고 |
|------|----------|------|
| `id` | `int64_t` | |
| `order_number` | `std::string` | 형식: `ORD-20240501-001` |
| `sample_id` | `std::string` | Sample.sample_id 참조 |
| `customer_name` | `std::string` | |
| `order_quantity` | `int64_t` | 10 ~ 500 (균등) |
| `order_status` | `int` | 아래 상태코드 참조 |

**주문상태 코드** (5단계)

| 값 | 의미 |
|----|------|
| `0` | Reserved |
| `1` | Rejected |
| `2` | Producing |
| `3` | Confirmed |
| `4` | Release |

### Production

| 필드 | C++ 타입 | 비고 |
|------|----------|------|
| `id` | `int64_t` | |
| `order_number` | `std::string` | Order.order_number 참조 |
| `sample_name` | `std::string` | |
| `order_quantity` | `int64_t` | |
| `shortage` | `int64_t` | 0 ~ order_quantity (균등) |
| `actual_production` | `int64_t` | `ceil(shortage / (yield_rate × 0.9))` |
| `ordered_at` | `std::string` | 형식: `"HH:MM"` (주문 접수 시각) |
| `estimated_completion` | `std::string` | 형식: `"HH:MM"` (총 생산 소요시간) |

---

## 모듈 설계

### `src/monitor/` 파일 구조

```
monitor/
├── CMakeLists.txt
├── domain/
│   └── types.hpp                    # Sample / Order / Production 구조체 + from_json
├── repository/
│   ├── sample_repository.hpp/.cpp   # DataStore → Sample 타입 쿼리
│   ├── order_repository.hpp/.cpp    # DataStore → Order 타입 쿼리 (상태 필터 포함)
│   └── production_repository.hpp/.cpp
└── ui/
    ├── table_printer.hpp/.cpp       # 컬럼 너비 자동 조정 출력
    └── app.hpp/.cpp                 # 메뉴 루프
```

### Repository 인터페이스

```cpp
// SampleRepository
std::vector<Sample>   find_all();
std::optional<Sample> find_by_sample_id(const std::string& sample_id);
void                  refresh();

// OrderRepository
std::vector<Order>   find_all();
std::vector<Order>   find_by_status(int status_code);
std::optional<Order> find_by_order_number(const std::string& order_number);
void                 refresh();

// ProductionRepository
std::vector<Production>   find_all();
std::optional<Production> find_by_order_number(const std::string& order_number);
void                      refresh();
```

`refresh()`는 DataStore를 파일에서 재로드하여 외부 변경(더미 재생성 등)을 반영한다.

### 콘솔 UI

```
=== DataMonitor ===
1. 시료(Sample) 목록
2. 주문(Order) 목록
3. 주문(Order) 상태별 조회
4. 생산(Production) 현황
0. 종료
> _
```

---

## 구현 단계

| 단계 | 작업 | 산출물 |
|------|------|--------|
| **0** | ~~CMake 연동 정비~~ (완료) | 루트 CMakeLists.txt, `src/monitor/CMakeLists.txt` |
| **1** | 도메인 타입 구현 | `domain/types.hpp` — `from_json` 구현 |
| **2** | Repository 구현 | `repository/*.cpp` (3개) 로직 작성 |
| **3** | 콘솔 UI 구현 | `ui/table_printer.cpp`, `ui/app.cpp` |
| **4** | `main.cpp` 연동 | 더미 데이터 생성 → `App::run()` 진입 |
| **5** | 빌드·동작 확인 | Release 빌드 후 콘솔 출력 검증 |

---

## 실행 흐름

```
main()
  ├─► generate_dummy_data(config)          # lib/dummy_generator
  │     ├── DataStore("samples.json")     write
  │     ├── DataStore("orders.json")      write
  │     └── DataStore("productions.json") write
  │
  └─► App::run()                           # src/monitor
        ├─► show_samples()
        │     SampleRepository::refresh() → DataStore("samples.json") → [Sample] → TablePrinter
        ├─► show_orders()
        │     OrderRepository::refresh()  → DataStore("orders.json")  → [Order]  → TablePrinter
        ├─► show_orders_by_status()
        │     OrderRepository::find_by_status(n)                       → [Order]  → TablePrinter
        └─► show_productions()
              ProductionRepository::refresh() → DataStore("productions.json") → [Production] → TablePrinter
```

---

## 제약 및 가정

- 이 POC는 **조회 전용**이다. `create` / `update` / `remove`는 Repository에서 노출하지 않는다.
- 데이터 파일 경로는 `App` / `DataPaths` 생성자 인수로 전달한다 (실행 디렉터리 기준 상대 경로).
- `ordered_at`·`estimated_completion`은 `"HH:MM"` 문자열로 저장되며, 정렬·연산 없이 표시만 한다.
- `dummy_generator`는 seed 42 고정(`std::mt19937`)으로 재현 가능한 데이터를 생성한다.
- DataStore는 파일 잠금이 없으므로 동시 쓰기 시 불일치가 발생할 수 있다. POC 범위에서는 허용한다.

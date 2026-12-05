# Пример: сервер отдаёт и принимает файл потоком

`GET /files/{name}` отдаёт файл по кускам, `PUT /files/{name}` принимает тело файла потоком
(`answer_before_data` + `handle_request_stream`)

Клиент к нему - пример `cxx_stream_client`
